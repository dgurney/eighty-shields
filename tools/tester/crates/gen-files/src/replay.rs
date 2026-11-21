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
//! - replay-drawn: a log as the replay screen draws it (replay_draw_turn): its cursor at one of its
//!   turns, whose entries are of the kinds the game adds, of players 0 to 31 and of a few tiles, so
//!   that tiles repeat; now and then more than ten cities founded in the turn, which grow the city
//!   tiles past their first ten slots;
//! - replay-undrawn: such a log as the screen's step back undoes it (replay_undraw_turn): the same,
//!   each entry with its second player too, a territory's old owner (0x22), none or a player;
//! - replay-city-tiles: the replay's vector of the tiles of a turn's cities (replay_city_tiles), as a
//!   draw leaves it: storage with room for a turn's tiles, which the resize's stub grows into, and
//!   some of it in use;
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
use civ3_gen::harness::{GenError, ESP0};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen::templates::ESP_SHIFT;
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
    Ok(place_list_nodes(rng, lay, st, values)?[0])
}

/// The same, its nodes: the head, then the values'.
fn place_list_nodes(rng: &mut Random, lay: &mut Layout, st: &mut State, values: &[i64]) -> Result<Vec<i64>, GenError> {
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
    Ok(ring)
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
        st.mark_reached(Where::Address(a + 0x24), Placed("replay-entry-text"), 4);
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
        st.mark_reached(Where::Address(a + 0x1C), Placed("replay-turn-unchecked"), 4);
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

// The kinds of the entries the game adds (replay.h's Replay::Kind), and the tiles they are of.
const KINDS: &[i64] = &[0, 1, 1, 2, 3, 4, 5, 6, 6, 7, 8, 10, 0xB, 0xC, 0xD, 0xE, 0xF];
// The kinds of the screen's log: every kind the game adds, the princess's pick-up (9,
// unit_commands.cpp) too, whose row the screen lists.
const SCREEN_KINDS: &[i64] = &[0, 1, 1, 2, 3, 4, 5, 6, 6, 7, 8, 9, 10, 0xB, 0xC, 0xD, 0xE, 0xF];
const XS: &[i64] = &[0, 5, 40, 135];
const YS: &[i64] = &[0, 3, 50, 136];
// The city tiles' slots: room for the most cities a drawn turn founds, and their pairs' x and y.
const CITY_TILE_ROOM: i64 = 40;
// The original's draw takes the pairs its resizes fill the tiles' new slots with from two locals that
// it never sets, 0x10 and 8 below its entry esp (0x0058b9b7, 0x0058ba71), which decide whether those
// slots count as free; the rewrite takes them free, x and y -1, as the slots of a razed city are
// (docs/re/departures.md, "The replay's new slots for founded cities"), which the world gives the
// original's frame too.
const DRAW_FILLS: i64 = ESP0 - ESP_SHIFT - 0x10;

fn drawn_entry(rng: &mut Random, lay: &mut Layout, st: &mut State, vtable: i64, kind: i64, undrawn: bool) -> Result<i64, GenError> {
    let a = entry(rng, lay, st, vtable)?;
    // Its player: a city's owner, a territory's new one, or none (0), which a territory lost to no one has.
    let player = if rng.random() < 0.3 { 0 } else { rng.randrange_to(32) };
    st.write(a + 0x1C, &[kind as u8, player as u8]);
    st.write(a + 0x1E, &(rng.choice(XS) as u16).to_le_bytes());
    st.write(a + 0x20, &(rng.choice(YS) as u16).to_le_bytes());
    if undrawn {
        // Its second player (replay_add's `other`): a territory's old owner, none (0) or a player; 0 for
        // the other kinds, as their adders give it.
        let other = if kind != 6 || rng.random() < 0.3 { 0 } else { rng.randrange(1, 32) };
        st.write(a + 0x22, &[other as u8]);
    }
    Ok(a)
}

/// A turn's entries for the draw: `n` of the game's kinds, or with `founded`, twelve to twenty cities
/// founded among them.
fn drawn_turn(rng: &mut Random, lay: &mut Layout, st: &mut State, vtable: i64, n: i64, founded: bool, undrawn: bool) -> Result<i64, GenError> {
    let a = turn(rng, lay, st, vtable, 0)?;
    let mut items = Vec::new();
    let cities = if founded { rng.randrange(12, 21) } else { 0 };
    for _ in 0..n + cities {
        let kind = if items.len() < cities as usize && rng.random() < 0.7 { 1 } else { rng.choice(KINDS) };
        items.push(drawn_entry(rng, lay, st, vtable, kind, undrawn)?);
    }
    let head = place_list(rng, lay, st, &items)?;
    st.write(a + 0x28, &d(head));
    st.write(a + 0x2C, &d(items.len() as i64));
    Ok(a)
}

/// The log for the draw: one to three turns, the cursor at one of their nodes.
fn drawn(cx: &mut Cx, vtable: i64, edge: Option<usize>, undrawn: bool) -> Result<i64, GenError> {
    let (n, founded) = match edge {
        Some(e) => ([0, 1, 4][e], false),
        None => (cx.rng.randrange_to(12), cx.rng.random() < 0.3),
    };
    let mut data = Sparse::new(LOG_SIZE as usize);
    dataio(cx.rng, &mut data, fourcc("replay"), vtable);
    let count = cx.rng.randrange(1, 4);
    let at = cx.rng.randrange_to(count);
    let mut turns = Vec::new();
    for i in 0..count {
        turns.push(if i == at { drawn_turn(cx.rng, cx.lay, cx.st, vtable, n, founded, undrawn)? } else { turn(cx.rng, cx.lay, cx.st, vtable, 0)? });
    }
    let nodes = place_list_nodes(cx.rng, cx.lay, cx.st, &turns)?;
    data.put_u32(0x20, nodes[0]);
    data.put_u32(0x24, count);
    data.put_u32(0x28, nodes[at as usize + 1]);
    cx.st.write(DRAW_FILLS, &[0xFF; 0x10]);
    let a = cx.lay.place(cx.rng, LOG_SIZE, 0)?;
    cx.st.write_sparse(a, &data);
    Ok(a)
}

/// The city tiles' vector: its header's bytes, its storage of room for a turn's tiles, of which a
/// few pairs are in use.
fn city_tiles(cx: &mut Cx) -> Result<Sparse, GenError> {
    let first = cx.lay.place(cx.rng, CITY_TILE_ROOM * 8, 0)?;
    let used = cx.rng.choice(&[0, 1, 10, 20]);
    let pairs: Vec<u8> = (0..used).flat_map(|_| [d(cx.rng.choice(&[-1, 0, 5, 40])), d(cx.rng.choice(&[-1, 0, 3, 50]))].concat()).collect();
    cx.st.write(first, &pairs);
    let mut data = Sparse::new(0x10);
    data.put(0, &[cx.rng.randrange_to(256) as u8]);
    data.put(4, &[d(first), d(first + 8 * used), d(first + 8 * CITY_TILE_ROOM)].concat());
    Ok(data)
}

/// An entry of `kind` as the game adds it for the screen's log (replay-undrawn's, with its second
/// player): the kinds of a city, a wonder, a king and a great leader with their name, which their adders
/// pass (city_founding.cpp, city_raze.cpp, city_capture.cpp, city_production.cpp, unit_life.cpp,
/// player_techs.cpp); and where the state has a world's map, at a tile of it: replay_add's callers pass
/// a city's or a unit's tile (also territory.cpp, unit_move.cpp, unit_finds.cpp, unit_commands.cpp,
/// combat_credit.cpp, player_government.cpp's capital, score.cpp's), whose x + y is even.
pub fn screen_entry(cx: &mut Cx, vtable: i64, kind: i64) -> Result<i64, GenError> {
    let e = drawn_entry(cx.rng, cx.lay, cx.st, vtable, kind, true)?;
    let named = matches!(kind, 0..=5 | 7 | 0xD);
    if named && cx.st.read_word32(e + 0x24) == Some(0) {
        let s = printable(cx.rng);
        let a = cx.lay.place(cx.rng, s.len() as i64 + 1, 0)?;
        cx.st.reserve(a, s.len() + 1)[..s.len()].copy_from_slice(&s);
        cx.st.write(e + 0x24, &d(a));
        cx.st.mark_reached(Where::Address(e + 0x24), Placed("replay-entry-text"), 4);
    }
    if let Some(m) = &cx.ctx.world_map {
        let (w, h) = (m.width, m.height);
        let y = cx.rng.randrange_to(h);
        let x = (cx.rng.randrange_to(w) & !1) | (y & 1);
        let x = if x >= w { x - 2 } else { x };
        cx.st.write(e + 0x1E, &(x as u16).to_le_bytes());
        cx.st.write(e + 0x20, &(y as u16).to_le_bytes());
    }
    Ok(e)
}

/// A log as the replay screen steps through it (civ3/ui/replay_screen.cpp), at the game's global
/// `replay`: one to four turns, numbered from 0 as replay_catch_up adds them, each of up to five
/// entries of the kinds the game adds, with their second players (replay-undrawn's); the cursor at
/// one of them; and the game's turn (Game::turn) the last's, or one past it, for which the screen's
/// catch-up adds one turn. Its turns' and entries' vtable is `vtable`, of LOG_GUESTS.
#[derive(Clone)]
pub struct ScreenLog {
    pub turns: Vec<i64>,
    pub nodes: Vec<i64>,
    pub cursor: usize,
}

pub fn screen_log(cx: &mut Cx, vtable: i64) -> Result<ScreenLog, GenError> {
    let count = cx.rng.randrange(1, 5);
    let mut turns = Vec::new();
    for number in 0..count {
        let a = turn(cx.rng, cx.lay, cx.st, vtable, 0)?;
        cx.st.write(a + 0x1C, &d(number));
        let n = cx.rng.randrange_to(6);
        let mut items = Vec::new();
        for _ in 0..n {
            let kind = cx.rng.choice(SCREEN_KINDS);
            items.push(screen_entry(cx, vtable, kind)?);
        }
        let head = place_list(cx.rng, cx.lay, cx.st, &items)?;
        cx.st.write(a + 0x28, &d(head));
        cx.st.write(a + 0x2C, &d(items.len() as i64));
        turns.push(a);
    }
    let nodes = place_list_nodes(cx.rng, cx.lay, cx.st, &turns)?;
    let cursor = cx.rng.randrange_to(count) as usize;
    let mut data = Sparse::new(LOG_SIZE as usize);
    dataio(cx.rng, &mut data, fourcc("replay"), vtable);
    data.put_u32(0x20, nodes[0]);
    data.put_u32(0x24, count);
    data.put_u32(0x28, nodes[cursor + 1]);
    let at = cx.places["replay"];
    cx.st.write_sparse(at, &data);
    let game_turn = count - 1 + cx.rng.randrange_to(2);
    cx.st.write(cx.places["game"] + 0x54, &d(game_turn));
    Ok(ScreenLog { turns, nodes, cursor })
}

/// The guests of the vtable of the log, its turns and its entries.
pub const LOG_GUESTS: &[(&str, Option<i64>)] = VTABLE;

/// That vtable: the callbacks at their slots, the rest of it any.
pub fn log_vtable(cx: &mut Cx) -> Result<i64, GenError> {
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
    Ok(vtable)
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
    if k.base == "replay-city-tiles" {
        return Ok(Val::Bytes(city_tiles(cx)?));
    }
    if k.base == "replay-bytes" {
        let owner = cx.ctx.get::<Object>().map_or("replay", |o| o.0);
        let data = read_bytes(cx.rng, owner, fourcc(owner), edge);
        let a = cx.lay.place(cx.rng, (data.len() as i64).max(ROOM), 0)?;
        cx.st.write(a, &data);
        return Ok(Val::Int(a));
    }
    let vtable = log_vtable(cx)?;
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
        "replay-drawn" => drawn(cx, vtable, edge, false)?,
        "replay-undrawn" => drawn(cx, vtable, edge, true)?,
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
            KindDecl::new("replay-drawn", EDGES).guests(VTABLE),
            KindDecl::new("replay-undrawn", EDGES).guests(VTABLE),
            KindDecl::new("replay-city-tiles", 1),
        ],
        // The objects first: the bytes are made for the object.
        looping: Some(Loop::Order(&["replay", "replay-global", "replay-turn", "replay-entry", "replay-bytes", "replay-room", "replay-drawn", "replay-undrawn", "replay-city-tiles"])),
        value: Some(value),
        ..Module::default()
    }
}
