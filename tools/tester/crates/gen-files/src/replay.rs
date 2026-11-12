//! The replay log (civ3/game/replay.cpp): the log, a turn and an entry, the ecx of
//! their functions, and the bytes their reads read and their writes write.
//!
//! - replay: the log (replay.h's Replay), its DataIO's FOURCC RPLS, with one to three turns in
//!   its list (it always has its first), each with up to three entries in its own, whose
//!   vtables are callbacks (VTABLE), their turns around the game's: the scalar deleting
//!   destructor that the log's clear calls, and the records' write, read and size, which step
//!   over a record by the DataIO's size; its cursor random;
//! - replay-global: such a log at the game's global (`replay`), as the exit's destroyer finds it;
//! - replay-turn: a turn of such a log, of the game's layout but for its DataIO's vtable, its
//!   FOURCC RPLT;
//! - replay-entry: an entry, its FOURCC RPLE, its text none, empty or a few characters;
//! - replay-room: the room the log's constructor makes a log in, the driver's fill;
//! - replay-bytes: room for what the writes write, holding the record that the read of the
//!   ecx's object reads: its FOURCC (an entry's now and then another), its count of turns or
//!   entries (now and then 0 or -1), and records of a few bytes for the nested reads to step
//!   over (now and then one of size -8, which the step makes 0, a failure); an entry's text
//!   after its block, or its NUL alone.
//!
//! The turns and entries that the reads and the log's constructor make take the vtables of
//! `replay_turn_vtable` and `replay_entry_vtable`, which the tests give the callbacks too.

use crate::d;
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State, Where};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;

// The objects' sizes, and a list node's: next, prev, value.
const LOG_SIZE: i64 = 0x2C;
const TURN_SIZE: i64 = 0x34;
const ENTRY_SIZE: i64 = 0x28;
const NODE_SIZE: i64 = 0xC;
// The DataIO's fields (dataio.h): vtable, last_error, fourcc, size, reserved, block_begin,
// block_end.
const DATAIO_FOURCC: usize = 0x8;
const DATAIO_SIZE: usize = 0xC;
// The bytes the writes get at least.
const ROOM: i64 = 0x400;
// The vtable of the nested turns and entries.
const VTABLE: &[(&str, Option<i64>)] = &[("thiscall1", Some(0)), ("record1", Some(8)), ("record_read", Some(0xC)), ("record0", Some(0x10))];
const EDGES: i64 = 3;
const EDGE_COUNTS: [i64; 3] = [0, 1, 3];

fn fourcc(base: &str) -> &'static [u8; 4] {
    match base {
        "replay" => b"RPLS",
        "replay-turn" => b"RPLT",
        _ => b"RPLE",
    }
}

/// The record sizes real games' DataIOs have: none for the log, a turn's 5 and an entry's 10,
/// else none.
fn record_sizes(fourcc: &[u8; 4]) -> &'static [i64] {
    match fourcc {
        b"RPLS" => &[0],
        b"RPLT" => &[0, 5],
        _ => &[0, 10],
    }
}

/// A DataIO's fields: the vtable, its own FOURCC, which its constructor sets, its record's size
/// and no block, which the functions' set_block give it.
fn dataio(rng: &mut Random, data: &mut Sparse, fourcc: &[u8; 4], vtable: i64) {
    data.put_u32(0, vtable);
    data.put(DATAIO_FOURCC, fourcc);
    data.put_u32(DATAIO_SIZE, rng.choice(record_sizes(fourcc)));
}

/// A std::list of `values`: its head node, linked to itself when empty.
fn place_list(rng: &mut Random, lay: &mut Layout, st: &mut State, values: &[i64]) -> Result<i64, GenError> {
    let mut ring = vec![lay.place(rng, NODE_SIZE, 0)?];
    for _ in values {
        ring.push(lay.place(rng, NODE_SIZE, 0)?);
    }
    let n = ring.len();
    for (i, node) in ring.iter().enumerate() {
        let value = if i > 0 { values[i - 1] } else { rng.getrandbits(32) };
        let out = st.reserve(*node, 12);
        out[0..4].copy_from_slice(&d(ring[(i + 1) % n]));
        out[4..8].copy_from_slice(&d(ring[(i + n - 1) % n]));
        out[8..12].copy_from_slice(&d(value));
    }
    Ok(ring[0])
}

/// A few printable characters, of 1 to 11.
fn printable(rng: &mut Random) -> Vec<u8> {
    let n = rng.randrange(1, 12);
    (0..n).map(|_| rng.randrange(0x20, 0x7F) as u8).collect()
}

fn text(rng: &mut Random, lay: &mut Layout, st: &mut State) -> Result<i64, GenError> {
    let r = rng.random();
    if r < 0.4 {
        return Ok(0);
    }
    let s = if r < 0.55 { Vec::new() } else { printable(rng) };
    let a = lay.place(rng, s.len() as i64 + 1, 0)?;
    st.reserve(a, s.len() + 1)[..s.len()].copy_from_slice(&s);
    Ok(a)
}

fn entry(rng: &mut Random, lay: &mut Layout, st: &mut State, vtable: i64) -> Result<i64, GenError> {
    let mut data = Sparse::new(ENTRY_SIZE as usize);
    dataio(rng, &mut data, fourcc("replay-entry"), vtable);
    let text = text(rng, lay, st)?;
    data.put_u32(0x24, text);
    let a = lay.place(rng, ENTRY_SIZE, 0)?;
    st.write_sparse(a, &data);
    if text != 0 {
        let why = "an entry's text: a great leader's name (combat_credit.cpp's replay_add of kind 0xd), or a saved game's (replay_entry_read, 0x0058ad10)";
        st.mark_reached(Where::Address(a + 0x24), why, 4);
    }
    Ok(a)
}

fn turn(rng: &mut Random, lay: &mut Layout, st: &mut State, vtable: i64, entries: i64) -> Result<i64, GenError> {
    let mut data = Sparse::new(TURN_SIZE as usize);
    dataio(rng, &mut data, fourcc("replay-turn"), vtable);
    let mut items = Vec::new();
    for _ in 0..entries {
        items.push(entry(rng, lay, st, vtable)?);
    }
    data.put_u32(0x28, place_list(rng, lay, st, &items)?);
    data.put_u32(0x2C, items.len() as i64);
    // Its turn around the game's (Game::turn, 0 to 5 in the tests), which replay_add adds a
    // turn for each turn since.
    let turn = rng.choice(&[0, 1, 2, 3, 5, -1]);
    data.put_u32(0x1C, turn);
    let a = lay.place(rng, TURN_SIZE, 0)?;
    st.write_sparse(a, &data);
    if turn < 0 {
        let why = "a turn a saved game's replay gives it, which its read takes unchecked (replay_turn_read, 0x0058ae50)";
        st.mark_reached(Where::Address(a + 0x1C), why, 4);
    }
    Ok(a)
}

/// n records of a few bytes for record_read to step over, one of size -8 now and then (a
/// failure).
fn records(rng: &mut Random, n: i64, out: &mut Vec<u8>) {
    for _ in 0..n {
        let size = if rng.random() < 0.08 { -8 } else { rng.randrange(0, 12) };
        out.extend(rng.randbytes(4));
        out.extend(d(size));
        out.extend(rng.randbytes(size.max(0) as usize));
    }
}

/// What the read of the object of `base` reads.
fn read_bytes(rng: &mut Random, base: &str, fourcc: &[u8; 4], edge: Option<usize>) -> Vec<u8> {
    let count = match edge {
        Some(e) => EDGE_COUNTS[e],
        None => rng.choice(&[0, 1, 2, 3, 3, -1]),
    };
    // Not a log's or a turn's record of another FOURCC: the DataIO's read shows the error and
    // reads nothing (0 bytes), and the log or turn then takes the FOURCC for its count of turns
    // or entries, which it allocates and reads past the record; no game writes one.
    if base == "replay" {
        let mut out = fourcc.to_vec();
        out.extend(d(count));
        records(rng, count.max(0), &mut out);
        return out;
    }
    if base == "replay-turn" {
        // The turn's own block, of as many bytes as its size says: a save whose block is longer
        // or shorter than its size would have the count and the entries after it read from the
        // other's bytes.
        let size = if rng.random() < 0.9 { 5 } else { rng.choice(&[0, 4, 8]) };
        let mut out = fourcc.to_vec();
        out.extend(d(size));
        out.extend(rng.randbytes(size as usize));
        out.extend(d(count));
        records(rng, count.max(0), &mut out);
        return out;
    }
    let size = if rng.random() < 0.9 { 10 } else { rng.choice(&[0, 4, 16]) };
    let s = if rng.random() < 0.4 { Vec::new() } else { printable(rng) };
    let mut out = if rng.random() < 0.9 { fourcc.to_vec() } else { rng.randbytes(4) };
    out.extend(d(size));
    out.extend(rng.randbytes(size as usize));
    out.extend(s);
    out.push(0);
    out
}

/// "replay-object": the base of the object the bytes are made for.
struct Object(&'static str);

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    // The log's turns and entries are allocated unchecked: the game would crash where an
    // allocation failed.
    cx.ctx.allocations_hold = true;
    if k.base == "replay-room" {
        return Ok(Val::Int(cx.lay.place(cx.rng, LOG_SIZE, 0)?));
    }
    if k.base == "replay-bytes" {
        let owner = cx.ctx.get::<Object>().map_or("replay", |o| o.0);
        let data = read_bytes(cx.rng, owner, fourcc(owner), edge);
        let a = cx.lay.place(cx.rng, (data.len() as i64).max(ROOM), 0)?;
        cx.st.write(a, &data);
        return Ok(Val::Int(a));
    }
    let mut words = [0i64; 5];
    for w in &mut words {
        *w = cx.rng.getrandbits(32);
    }
    for (g, o) in VTABLE {
        words[o.unwrap() as usize / 4] = cx.guests[*g].entry();
    }
    let vtable = cx.lay.place(cx.rng, 4 * words.len() as i64, 0)?;
    let out: Vec<u8> = words.iter().flat_map(|w| d(*w)).collect();
    cx.st.write(vtable, &out);
    cx.ctx.set(Object(k.base));
    let n = match edge {
        Some(e) => EDGE_COUNTS[e],
        None => cx.rng.randrange_to(4),
    };
    Ok(Val::Int(match k.base {
        "replay" | "replay-global" => {
            // The game's log always has its first turn, which the constructor and the clear add.
            let n = n.max(1);
            let mut data = Sparse::new(LOG_SIZE as usize);
            dataio(cx.rng, &mut data, fourcc("replay"), vtable);
            let mut turns = Vec::new();
            for _ in 0..n {
                let entries = cx.rng.randrange_to(4);
                turns.push(turn(cx.rng, cx.lay, cx.st, vtable, entries)?);
            }
            data.put_u32(0x20, place_list(cx.rng, cx.lay, cx.st, &turns)?);
            data.put_u32(0x24, turns.len() as i64);
            // The game's log at its global, as the exit's destroyer finds it.
            if k.base == "replay-global" {
                return Ok(Val::Bytes(data));
            }
            let a = cx.lay.place(cx.rng, LOG_SIZE, 0)?;
            cx.st.write_sparse(a, &data);
            a
        }
        "replay-turn" => turn(cx.rng, cx.lay, cx.st, vtable, n)?,
        _ => entry(cx.rng, cx.lay, cx.st, vtable)?,
    }))
}

pub fn module() -> Module {
    Module {
        name: "replay",
        kinds: vec![
            KindDecl::new("replay", EDGES).guests(VTABLE),
            KindDecl::new("replay-global", EDGES).guests(VTABLE),
            KindDecl::new("replay-turn", EDGES).guests(VTABLE),
            KindDecl::new("replay-entry", EDGES).guests(VTABLE),
            KindDecl::new("replay-bytes", EDGES),
            KindDecl::new("replay-room", 1),
        ],
        // The objects first: the bytes are made for the object.
        looping: Some(Loop::Order(&["replay", "replay-global", "replay-turn", "replay-entry", "replay-bytes", "replay-room"])),
        value: Some(value),
        ..Module::default()
    }
}
