//! rules.py: the scenario's rules (civ3/game/biq/): unit types, terrains and resources,
//! their records as a BIQ file has them, which a stream of the stdio world reads, and the
//! scenario's fields that the sections' readers and resizes use. The kinds, whose edge
//! cases combine:
//!
//! - unit-type: a unit type of random bytes whose three lists' vectors (world::INT_LIST)
//!   are null or hold a few ints in the data region, by LIST_EDGES each;
//! - int-list: one such list on its own;
//! - terrain: a terrain whose resource bits are its own block of the bytes its count
//!   needs, or null for no resources (TERRAIN_EDGES);
//! - unit-type-stream, terrain-stream, resource-stream: a stream on a file that holds a
//!   record, its length and its fields, with what follows it: each record of every length
//!   up to its fields' and beyond, cut at each field and within each, with lists of several
//!   counts and resource bits of several counts, and of a file that ends early;
//! - int-list-stream: a stream on a list's bytes, its field, its count and its ints, of
//!   several counts; biq-unread, an argument after it, the bytes of the record left (a
//!   dword it points to), each around the list's;
//! - unit-types-stream, terrains-stream: a stream on a section: its tag, a count and the
//!   records (of 12, 13, 14 and other counts of terrains, records cut short among them; a
//!   PRTO file with fewer than its count);
//! - rules-scenario: the scenario's fields (world::SCENARIO_FIELDS), placed where the
//!   scenario would have them, of each version that the readers tell apart (and those
//!   around them), with arrays of unit types and terrains to free or none;
//! - record-count, resource-count: counts for the resizes and the terrains' bits (NUMERIC).
//!
//! A stream is one of its own on a file of the stdio world's file system that it rewrites
//! (files::read_stream).

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{DATA, DATA_SIZE, FIXED_SLOTS_END, GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State, Where};
use civ3_gen_checks::real_biq;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files;
use civ3_gen_world::world::{INT_LIST, SCENARIO_FIELDS, TERRAIN, UNIT_TYPE, UNIT_TYPE_LISTS};
use std::sync::OnceLock;

/// The counts the resizes take: none, a few, the terrains' and resources' (a file's counts,
/// which no editor writes negative).
pub const RECORD_COUNT_EDGES: [i64; 6] = [0, 1, 2, 3, 14, 26];
/// The terrains' counts of resources: none, around a byte's bits and the scenario's 26.
pub const RESOURCE_COUNT_EDGES: [i64; 6] = [0, 1, 7, 8, 9, 26];

fn numeric(rng: &mut Random, base: &str) -> i64 {
    let record = base == "record-count";
    if rng.random() < 0.2 {
        return rng.choice(if record { &RECORD_COUNT_EDGES } else { &RESOURCE_COUNT_EDGES });
    }
    rng.randrange(0, if record { 20 } else { 80 })
}

/// A list's vector: (capacity, size) in ints, or None for no block.
pub type ListState = Option<(i64, i64)>;
const LIST_EDGES: [ListState; 6] = [None, Some((0, 0)), Some((2, 2)), Some((3, 1)), Some((5, 5)), Some((8, 3))];
// Unit types' lists: the three lists' states.
const UNIT_EDGES: [[ListState; 3]; 4] = [
    [None, None, None],
    [Some((0, 0)), None, Some((3, 1))],
    [Some((2, 2)), Some((5, 5)), Some((8, 3))],
    [Some((8, 3)), Some((0, 0)), Some((2, 2))],
];
// Terrains: the count of resources and unknown_80 (0 after reading a record without it).
// Readers allocate their bits; set_resource_count's callers pass allocate = 1, so none leaves
// borrowed bits.
const TERRAIN_EDGES: [(i64, i64); 7] = [(0, 3), (26, 3), (9, 3), (1, 3), (64, 3), (2, 3), (26, 0)];
// The versions the readers tell apart, (major, minor), and those next to them: the readers
// compare major + minor * 0.01f with 12.03, 12.0 and 12.02 (TERR), 3.09, 3.13, 11.10 and
// 11.12 (TERR), and 10.0, 2.11, 11.0, 11.01, 11.03 and 11.05 (PRTO).
const VERSION_EDGES: [(i64, i64); 23] = [
    (12, 8), (12, 3), (12, 2), (12, 1), (12, 0), (11, 12), (11, 11), (11, 10), (11, 5), (11, 4), (11, 3), (11, 2),
    (11, 1), (11, 0), (10, 0), (9, 99), (3, 13), (3, 12), (3, 9), (3, 8), (2, 11), (2, 10), (2, 0),
];
// The scenario's old arrays: the unit types' and terrains' records, each version with 0 and 2.
const SCENARIO_OLD: [i64; 2] = [0, 2];
const SCENARIO_EDGES: usize = VERSION_EDGES.len() * SCENARIO_OLD.len();
// The sections: their counts of records, and whether the file ends before them.
// No negative count of unit types: the reader allocates for it unchecked (README.md,
// "Reachable states").
const UNIT_SECTION_EDGES: [(i64, bool); 5] = [(1, false), (0, false), (2, false), (3, false), (3, true)];
const TERRAIN_SECTION_EDGES: [(i64, bool); 7] =
    [(14, false), (12, false), (13, false), (0, false), (1, false), (M32, false), (2, false)];

fn place(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &[u8]) -> Result<i64, GenError> {
    let a = lay.place(rng, (data.len() as i64).max(4), 0)?;
    st.write(a, data);
    Ok(a)
}

fn place_sparse(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &Sparse) -> Result<i64, GenError> {
    let a = lay.place(rng, (data.len() as i64).max(4), 0)?;
    st.write_sparse(a, data);
    Ok(a)
}

/// The first of up to 8 records drawn from the install's section that `decode` takes.
pub fn real_record<T>(rng: &mut Random, tag: &str, decode: impl Fn(&[u8]) -> Option<T>) -> Option<T> {
    let recs = real_biq::file_records(tag);
    if recs.is_empty() {
        return None;
    }
    for _ in 0..8 {
        let real = decode(rng.choice_ref(recs));
        if real.is_some() {
            return real;
        }
    }
    None
}

/// A name field of n bytes: a name and NULs, or now and then n bytes of text without a NUL.
fn name(rng: &mut Random, n: usize) -> Vec<u8> {
    const LETTERS: &[u8] = b"abcdefXYZ_ ";
    if rng.random() < 0.1 {
        return (0..n).map(|_| rng.choice(LETTERS)).collect();
    }
    let k = rng.randrange_to(n as i64) as usize;
    let mut s: Vec<u8> = (0..k).map(|_| rng.choice(LETTERS)).collect();
    s.resize(n, 0);
    s
}

fn i32le(v: i64) -> Vec<u8> {
    (v as u32).to_le_bytes().to_vec()
}

fn small(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.6 {
        rng.choice(&[0, 1, 2, 3, 10, 100, M32])
    } else if r < 0.9 {
        rng.randrange(-5, 50)
    } else {
        rng.getrandbits(32)
    }
}

fn bits(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.7 {
        rng.getrandbits(32) & rng.getrandbits(32)
    } else {
        // Python's tuple draws its last item before the choice.
        let bit = 1 << rng.randrange_to(32);
        rng.choice(&[0, M32, bit])
    }
}

fn int_list_fields(rng: &mut Random, count: i64) -> Vec<Vec<u8>> {
    let first = if rng.random() < 0.8 { 1 } else { small(rng) };
    let mut f = vec![i32le(first), i32le(count)];
    f.extend((0..count).map(|_| i32le(small(rng))));
    f
}

fn small_field(rng: &mut Random) -> Vec<u8> {
    i32le(small(rng))
}

fn bits_field(rng: &mut Random) -> Vec<u8> {
    i32le(bits(rng))
}

fn small_fields(rng: &mut Random, n: usize) -> Vec<Vec<u8>> {
    (0..n).map(|_| small_field(rng)).collect()
}

fn bool_byte(rng: &mut Random) -> Vec<u8> {
    vec![rng.choice(&[0u8, 1])]
}

/// A unit type's fields in the file, one bytes object each (a list's first field, count and
/// each int apart).
pub fn unit_type_fields(rng: &mut Random, lists: [i64; 3]) -> Vec<Vec<u8>> {
    let mut f = vec![i32le(rng.choice(&[0, 1])), name(rng, 32), name(rng, 32)];
    f.extend(small_fields(rng, 13));
    f.push(small_fields(rng, 3).concat());
    f.extend((0..5).map(|_| bits_field(rng)));
    f.extend(small_fields(rng, 3));
    f.push((0..5).map(|_| bits_field(rng)).collect::<Vec<_>>().concat());
    f.push(small_field(rng));
    f.push((0..14).map(|_| rng.choice(&[0u8, 0, 1])).collect());
    let cost_format = if rng.random() < 0.6 {
        7
    } else {
        // Python's tuple draws its last item before the choice.
        let last = small(rng);
        rng.choice(&[0, 6, 8, M32, last])
    };
    f.push(i32le(rng.choice(&[0, 1])));
    f.push(i32le(cost_format));
    f.push(small_field(rng));
    f.extend(int_list_fields(rng, lists[0]));
    f.push(small_field(rng));
    f.extend(int_list_fields(rng, lists[1]));
    f.extend(int_list_fields(rng, lists[2]));
    // Python's unpack and pack of the float keep a NaN's bits: these are its random bytes.
    let strength = if rng.random() < 0.9 {
        rng.choice(&[0.0f32, 1.0, 0.5, 2.0]).to_le_bytes().to_vec()
    } else {
        rng.randbytes(4)
    };
    f.push(bool_byte(rng));
    f.push(strength);
    f.push(bits_field(rng));
    f.push(small_field(rng));
    f
}

/// A terrain's fields in the file; `count` is its count of resources as an unsigned dword.
pub fn terrain_fields(rng: &mut Random, count: i64) -> Vec<Vec<u8>> {
    let n = if count < 0x80000000 { (count + 7) >> 3 } else { ((count - (1 << 32) + 7) >> 3).max(0) };
    let mut f = vec![i32le(count), rng.randbytes(n as usize), name(rng, 32), name(rng, 32)];
    f.extend(small_fields(rng, 5));
    f.push(small_fields(rng, 3).concat());
    f.extend(small_fields(rng, 2));
    f.extend((0..8).map(|_| bool_byte(rng)));
    let unknown = if rng.random() < 0.8 { 3 } else { small(rng) };
    f.push(i32le(unknown));
    f.push(bool_byte(rng));
    f.extend(small_fields(rng, 8));
    f.push(name(rng, 32));
    f.push(name(rng, 32));
    f.push(small_field(rng));
    f.push(bits_field(rng));
    // Python's tuple draws its last item before the choice.
    let last = small(rng);
    f.push(i32le(rng.choice(&[50, 0, last])));
    f
}

/// A resource's fields in the file.
pub fn resource_fields(rng: &mut Random) -> Vec<Vec<u8>> {
    let mut f = vec![name(rng, 24), name(rng, 32)];
    f.extend(small_fields(rng, 5));
    f.push(small_fields(rng, 3).concat());
    f
}

/// The lengths of a record cut at each field and within each.
fn cuts(fields: &[Vec<u8>]) -> Vec<i64> {
    let (mut out, mut total) = (Vec::new(), 0);
    for f in fields {
        let n = f.len() as i64;
        out.push(total);
        if n > 1 {
            // A cut within a field, the same for every state.
            out.push(total + (n / 2).max(1));
        }
        total += n;
    }
    out.extend([total, total + 1, total + 9]);
    out
}

/// A record's bytes: its length (all its fields' if None) and its fields.
fn record(fields: &[Vec<u8>], length: Option<i64>) -> Vec<u8> {
    let body = fields.concat();
    let mut out = i32le(length.unwrap_or(body.len() as i64));
    out.extend(body);
    out
}

// The edge records of each stream: the lists' or resources' counts and the record's length.
// A terrain's shape is its count in the first, a resource has none.
const UNIT_LISTS: [[i64; 3]; 3] = [[0, 0, 0], [2, 0, 1], [0, 3, 0]];
// A unit type's fields to the end of the group that holds its old orders and air missions
// (unit_type_fields: to hit_point_bonus).
const OLD_ACTIONS_END: usize = 25;
const TERRAIN_COUNTS: [i64; 5] = [26, 0, 9, 1, M32];

type RecordEdges = Vec<([i64; 3], i64)>;

fn unit_record_edges() -> &'static RecordEdges {
    static EDGES: OnceLock<RecordEdges> = OnceLock::new();
    EDGES.get_or_init(|| {
        let mut rng = Random::from_int(0);
        let mut out = Vec::new();
        for lists in UNIT_LISTS {
            out.extend(cuts(&unit_type_fields(&mut rng, lists)).into_iter().map(|cut| (lists, cut)));
        }
        out
    })
}

fn terrain_record_edges() -> &'static RecordEdges {
    static EDGES: OnceLock<RecordEdges> = OnceLock::new();
    EDGES.get_or_init(|| {
        let mut rng = Random::from_int(0);
        let mut out = Vec::new();
        for count in TERRAIN_COUNTS {
            out.extend(cuts(&terrain_fields(&mut rng, count)).into_iter().map(|cut| ([count, 0, 0], cut)));
        }
        out
    })
}

fn resource_record_edges() -> &'static RecordEdges {
    static EDGES: OnceLock<RecordEdges> = OnceLock::new();
    EDGES.get_or_init(|| cuts(&resource_fields(&mut Random::from_int(0))).into_iter().map(|cut| ([0; 3], cut)).collect())
}

// A list's count of ints, then the bytes left of the record (biq-unread): none, less than
// its field, its field, less than the count, the count, as far as each int, all, and more.
const INT_LIST_COUNTS: [i64; 6] = [0, 1, 2, 3, 5, 9];
const UNREAD_EDGES: i64 = 9;

/// A vector's first, last and end: null, or a block of `capacity` ints holding `size` (with
/// ints past it, to `room`, for a count past it).
fn vector(rng: &mut Random, lay: &mut Layout, st: &mut State, state: ListState, room: i64) -> Result<(i64, i64, i64), GenError> {
    let Some((capacity, size)) = state else {
        return Ok((0, 0, 0));
    };
    // Each a PRTO record's index, as the lists hold unit types.
    let ints: Vec<u8> = (0..capacity.max(room).max(1)).flat_map(|_| (rng.randrange_to(32) as u32).to_le_bytes()).collect();
    let block = place(rng, lay, st, &ints)?;
    Ok((block, block + 4 * size, block + 4 * capacity))
}

fn random_list_state(rng: &mut Random) -> ListState {
    if rng.random() < 0.4 {
        return None;
    }
    let capacity = rng.randrange_to(8);
    Some((capacity, rng.randrange_to(capacity + 1)))
}

/// A list as its reader leaves it, at `at` of `data`: the count its vector's size (none for
/// no block), or now and then another of a block's (README.md, "Reachable states": the
/// record's write goes by the count, and reads past a vector that holds fewer).
fn list_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, state: ListState, data: &mut Sparse, at: usize, unknown_0: i64) -> Result<(), GenError> {
    let size = state.map_or(0, |s| s.1);
    let count = if state.is_none() || rng.random() < 0.85 {
        size
    } else {
        rng.choice(&[0, 1, 3, size + 1, size + 2])
    };
    // The ints past the vector's that a count past its size reads are what the heap holds
    // after it: any.
    let (first, last, end) = vector(rng, lay, st, state, count)?;
    let s = INT_LIST;
    let at = at as i64;
    s.f("unknown_0").set_in(data, unknown_0, 0, at);
    s.f("first").set_in(data, first, 0, at);
    s.f("last").set_in(data, last, 0, at);
    s.f("end").set_in(data, end, 0, at);
    s.f("count").set_in(data, count, 0, at);
    Ok(())
}

/// A unit type as its reader leaves it: a real scenario's PRTO record (real_biq::unit_type)
/// where the install has one, with lists of the edge case's or any shape.
pub fn unit_type(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<Sparse, GenError> {
    let lists = match edge {
        Some(e) => UNIT_EDGES[e],
        None => [random_list_state(rng), random_list_state(rng), random_list_state(rng)],
    };
    let mut data = Sparse::new(UNIT_TYPE.size as usize);
    let real = real_record(rng, "PRTO", real_biq::unit_type);
    if let Some(r) = &real {
        data.put(0, &r.0);
    }
    for (i, (at, state)) in UNIT_TYPE_LISTS.iter().zip(lists).enumerate() {
        list_bytes(rng, lay, st, state, &mut data, *at as usize, real.as_ref().map_or(0, |r| r.1[i]))?;
    }
    Ok(data)
}

/// A terrain as its reader leaves it.
pub fn terrain(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<Sparse, GenError> {
    let (count, unknown) = match edge {
        Some(e) => TERRAIN_EDGES[e],
        None => (rng.choice(&RESOURCE_COUNT_EDGES), 3),
    };
    let t = TERRAIN;
    let mut data = Sparse::new(t.size as usize);
    // A real scenario's record as its reader leaves it (real_biq), which the writer writes
    // whole; in the random states with its own resources' bits.
    if let Some(real) = real_record(rng, "TERR", real_biq::terrain) {
        data.put(0, &real.0);
        if edge.is_none() {
            let bits = if t.f("resource_count").get(&data, 0) != 0 { place(rng, lay, st, &real.1)? } else { 0 };
            t.set(&mut data, "resource_bits", bits);
            t.set(&mut data, "resource_bits_borrowed", 0);
            t.set(&mut data, "unread", 0);
            return Ok(data);
        }
    }
    t.set(&mut data, "resource_count", count);
    let n = if count < 0x80000000 { (count + 7) >> 3 } else { 0 };
    let bits = if count != 0 {
        let block = rng.randbytes(n as usize);
        place(rng, lay, st, &block)?
    } else {
        0
    };
    t.set(&mut data, "resource_bits", bits);
    t.set(&mut data, "resource_bits_borrowed", 0);
    // Its flags, which a record of an old format keeps but for the bits the reader sets:
    // those of a reading before, of the defined bits (biq::Terrain::Flags).
    t.set(&mut data, "flags", rng.choice(&[0, 0, 1, 2, 3, 4, 0xC]));
    // And its bytes of whether cities, colonies and units may be on it (biq/terrain.h, 0x78
    // to 0x7b), which a record of an old format that ends before them keeps: as a reading
    // leaves them, 0 or 1.
    for field in ["allow_cities", "allow_colonies", "impassable", "impassable_by_wheeled"] {
        t.set(&mut data, field, rng.choice(&[0, 0, 1]));
    }
    t.set(&mut data, "unknown_80", unknown);
    if unknown == 0 {
        // terrain_read (0x005e9300) defaults this missing field to zero, recomputes the low
        // flags and defaults disease_strength; the landmark fields keep what an earlier
        // read left in the object.
        let flags = (t.f("flags").get(&data, 0) & !0xF)
            | t.f("impassable").get(&data, 0)
            | t.f("impassable_by_wheeled").get(&data, 0) << 1;
        t.set(&mut data, "flags", flags);
        t.set(&mut data, "disease_strength", 50);
    }
    Ok(data)
}

/// A record of unit-type-stream, terrain-stream or resource-stream: in the edge states each
/// of the edge records, then one whose file ends early and one whose length is 0, and
/// otherwise mostly a whole one.
fn record_stream_data(rng: &mut Random, base: &str, edge: Option<usize>) -> Vec<u8> {
    let edges = match base {
        "unit-type-stream" => unit_record_edges(),
        "terrain-stream" => terrain_record_edges(),
        _ => resource_record_edges(),
    };
    let (shape, length, early) = match edge {
        Some(e) if e < edges.len() => (edges[e].0, Some(edges[e].1), false),
        _ => {
            let shape = if base != "unit-type-stream" {
                rng.choice_ref(edges).0
            } else {
                const SHAPES: [i64; 6] = [0, 0, 0, 1, 2, 4];
                [rng.choice(&SHAPES), rng.choice(&SHAPES), rng.choice(&SHAPES)]
            };
            let r = rng.random();
            let mut length = if r < 0.6 {
                None
            } else if r < 0.9 {
                Some(rng.choice_ref(edges).1)
            } else {
                Some(rng.getrandbits(8))
            };
            let early = match edge {
                Some(e) => e == edges.len(),
                None => rng.random() < 0.05,
            };
            if edge == Some(edges.len() + 1) {
                length = Some(0);
            }
            (shape, length, early)
        }
    };
    let fields = match base {
        "unit-type-stream" => unit_type_fields(rng, shape),
        "terrain-stream" => terrain_fields(rng, shape[0]),
        _ => resource_fields(rng),
    };
    let mut data = record(&fields, length);
    // A file that ends early ends there: what follows a record cut short in the file is no
    // field of it (a list's count of random bytes, which the reader allocates for unchecked).
    if early {
        data.truncate(rng.randrange_to(data.len() as i64 + 1) as usize);
        // Not inside a terrain's count of resources: a read of part of it keeps the bytes
        // of the count before it above those it read, a count that no file has, which the
        // reader allocates bits for.
        if base == "terrain-stream" && 4 < data.len() && data.len() < 8 {
            data.truncate(4);
        }
    }
    // Bytes after the record, but not after a file that ends inside it, whose reads past it
    // would take its count from them.
    let n = rng.choice(&[0, 8, 64]);
    let tail = rng.randbytes(n);
    if !early {
        data.extend(tail);
    }
    data
}

/// A section: its tag, its count and the records, each mostly whole, the others of a shorter
/// or longer length, each ending where its length says, so that the next one starts there.
/// With `old_actions` (a scenario before 10.0, whose reader translates the old orders and air
/// missions), a unit type's record is never cut before its old fields' group ends: the files
/// of those versions have them, and are shorter at their last fields.
fn section_data(rng: &mut Random, base: &str, edge: Option<usize>, old_actions: bool) -> Vec<u8> {
    let units = base == "unit-types-stream";
    let edges: &[(i64, bool)] = if units { &UNIT_SECTION_EDGES } else { &TERRAIN_SECTION_EDGES };
    let (count, short) = match edge {
        Some(e) => edges[e],
        None => {
            let count = rng.choice_ref(edges).0;
            (count, rng.random() < 0.05)
        }
    };
    // Not a TERR section with fewer records than its count: the record after its last would
    // read its length and count of resources from the bytes after the file's or the
    // allocator's, and allocate as many bits. Nor a PRTO section of a version before 10.0 with
    // fewer: the translation of the old actions would make the missing record's actions of
    // the allocator's bytes (#268).
    let short = short && units && !old_actions;
    let n = if count < 0x80000000 { count } else { 0 };
    let mut out = if units { b"PRTO".to_vec() } else { b"TERR".to_vec() };
    out.extend(i32le(count));
    for _ in 0..if short { n - 1 } else { n } {
        let fields = if units {
            const SHAPES: [i64; 5] = [0, 0, 0, 1, 3];
            let lists = [rng.choice(&SHAPES), rng.choice(&SHAPES), rng.choice(&SHAPES)];
            unit_type_fields(rng, lists)
        } else {
            let count = if rng.random() < 0.8 { 26 } else { rng.choice(&TERRAIN_COUNTS) };
            terrain_fields(rng, count)
        };
        if rng.random() < 0.15 {
            // A terrain's count of resources whole: a new record's count is what the
            // allocator left (no constructor sets it), for which a record without one
            // allocates its bits, and old files' records are shorter at their last fields.
            let least = if old_actions && units { fields[..OLD_ACTIONS_END].concat().len() as i64 } else { 0 };
            let at: Vec<i64> = cuts(&fields).into_iter().filter(|c| (units || *c >= 4) && *c >= least).collect();
            let length = rng.choice(&at);
            let mut rec = record(&fields, Some(length));
            rec.extend(rng.randbytes(9));
            rec.truncate(4 + length as usize);
            out.extend(rec);
        } else {
            out.extend(record(&fields, None));
        }
    }
    out.extend(rng.randbytes(16));
    out
}

/// An array of n records with its count before it, or null for none.
fn old_array(rng: &mut Random, lay: &mut Layout, st: &mut State, n: i64, size: i64, make: fn(&mut Random, &mut Layout, &mut State, Option<usize>) -> Result<Sparse, GenError>) -> Result<i64, GenError> {
    if n == 0 {
        return Ok(0);
    }
    let a = lay.place(rng, 4 + n * size, 0)?;
    st.write_le(a, n, 4);
    for k in 0..n {
        let record = make(rng, lay, st, None)?;
        st.write_sparse(a + 4 + k * size, &record);
    }
    Ok(a + 4)
}

fn scenario_field(name: &str) -> i64 {
    SCENARIO_FIELDS.iter().find(|f| f.0 == name).unwrap_or_else(|| panic!("no scenario field {name}")).1
}

/// The scenario's fields where the scenario would have them: an address whose fields
/// (world::SCENARIO_FIELDS) are all free in the data region, so that the code reads and writes
/// them there; the rest of the scenario is other placements, which the code does not touch.
/// Returns it and whether its version is before 10.0, whose readers translate the old actions.
fn scenario(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<(i64, bool), GenError> {
    let ((major, minor), old) = match edge {
        Some(e) => (VERSION_EDGES[e / SCENARIO_OLD.len()], SCENARIO_OLD[e % SCENARIO_OLD.len()]),
        None => {
            let version = if rng.random() < 0.8 {
                rng.choice(&VERSION_EDGES)
            } else {
                let major = rng.randrange(2, 13);
                (major, rng.randrange_to(20))
            };
            (version, rng.choice(&[0, 1, 2]))
        }
    };
    let last = SCENARIO_FIELDS.iter().map(|f| f.1 + f.2).max().unwrap();
    let mut found = None;
    for _ in 0..4000 {
        let base = (DATA + rng.randrange(FIXED_SLOTS_END, DATA_SIZE - 0x100 - last)) & !3;
        if lay.free(base, base + 4) && SCENARIO_FIELDS.iter().all(|f| lay.free(base + f.1, base + f.1 + f.2)) {
            found = Some(base);
            break;
        }
    }
    let Some(base) = found else {
        return Err(GenError::Invalid("no room in the data region for the scenario's fields".to_owned()));
    };
    // Its start too, so that no other object is where it starts (which the range check would
    // take for its first fields).
    lay.push_span((base, base + 4));
    for f in &SCENARIO_FIELDS {
        lay.push_span((base + f.1, base + f.1 + f.2));
        // The scenario is those fields alone (ranges.check's parts).
        st.parts.push(vec![base + f.1, base + f.1 + f.2]);
    }
    const PATH: &[u8] = b"C:\\Civ3\\Conquests\\Scenarios\\x.biq";
    let n = rng.randrange(1, 40) as usize;
    let mut path = PATH[..n.min(PATH.len())].to_vec();
    path.push(0);
    st.write(base + scenario_field("load_path"), &path);
    st.write_le(base + scenario_field("version_major"), major, 4);
    st.write_le(base + scenario_field("version_minor"), minor, 4);
    let version = major as f64 + minor as f64 * 0.01;
    // The counts of the old arrays as their reading left them (the base unit types among the
    // unit types), and the old format by the version (scenario.h: before 12.03).
    st.write_le(base + scenario_field("unit_type_count"), old, 4);
    st.write_le(base + scenario_field("base_unit_type_count"), rng.randrange_to(old + 1), 4);
    st.write_le(base + scenario_field("terrain_count"), old, 4);
    st.write_le(base + scenario_field("old_format"), (version < 12.03) as i64, 4);
    // GOOD's count, which its reader read before (the terrains' readers allocate a bit for
    // each resource): a scenario's.
    let resources = if rng.random() < 0.3 { rng.choice(&[0, 1, 7, 8, 9, 26]) } else { rng.randrange_to(27) };
    st.write_le(base + scenario_field("resource_count"), resources, 4);
    let units = old_array(rng, lay, st, old, UNIT_TYPE.size, unit_type)?;
    let terrains = old_array(rng, lay, st, old, TERRAIN.size, terrain)?;
    st.write_le(base + scenario_field("unit_types"), units, 4);
    st.write_le(base + scenario_field("terrains"), terrains, 4);
    // Python's tuple draws its last item before the choice.
    let any = DATA + rng.randrange_to(DATA_SIZE);
    st.write_le(base + scenario_field("resources"), rng.choice(&[0, any]), 4);
    Ok((base, version < 10.0))
}

// `ctx["int-list"]`: the count and bytes of the state's int-list-stream.
struct IntListStream(i64, i64);
// `ctx["rules-old-actions"]`.
struct OldActions(bool);

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let a = match k.base {
        "unit-type" => {
            let data = unit_type(cx.rng, cx.lay, cx.st, edge)?;
            let at = place_sparse(cx.rng, cx.lay, cx.st, &data)?;
            for offset in UNIT_TYPE_LISTS {
                let pointer = offset + INT_LIST.offset("first", 0);
                if data.get_u32(pointer as usize) != 0 {
                    cx.st.mark_reached(
                        Where::Address(at + pointer),
                        "unit_type_read reads each PRTO list with int_list_read, which allocates its items",
                        4,
                    );
                }
            }
            at
        }
        "int-list" => {
            let state = match edge {
                Some(e) => LIST_EDGES[e],
                None => random_list_state(cx.rng),
            };
            let mut data = Sparse::new(INT_LIST.size as usize);
            list_bytes(cx.rng, cx.lay, cx.st, state, &mut data, 0, 0)?;
            place_sparse(cx.rng, cx.lay, cx.st, &data)?
        }
        "terrain" => {
            // Its resources' bits are allocated unchecked: the game would crash where the
            // allocation failed.
            cx.ctx.allocations_hold = true;
            let data = terrain(cx.rng, cx.lay, cx.st, edge)?;
            let at = place_sparse(cx.rng, cx.lay, cx.st, &data)?;
            if TERRAIN.f("unknown_80").get(&data, 0) == 0 {
                cx.st.mark_reached(
                    Where::Address(at + TERRAIN.offset("unknown_80", 0)),
                    "terrain_read defaults unknown_80 to 0 when the record ends before it",
                    4,
                );
            }
            at
        }
        "rules-scenario" => {
            let (at, old_actions) = scenario(cx.rng, cx.lay, cx.st, edge)?;
            cx.ctx.set(OldActions(old_actions));
            at
        }
        "int-list-stream" => {
            // Its reader allocates the list unchecked.
            cx.ctx.allocations_hold = true;
            let count = match edge {
                Some(e) => INT_LIST_COUNTS[e],
                None => {
                    // Python's list holds this before the choice.
                    let last = small(cx.rng).rem_euclid(16);
                    let mut counts = INT_LIST_COUNTS.to_vec();
                    counts.push(last);
                    cx.rng.choice(&counts)
                }
            };
            let mut data = int_list_fields(cx.rng, count).concat();
            cx.ctx.set(IntListStream(count, data.len() as i64));
            let n = cx.rng.choice(&[0, 8]);
            data.extend(cx.rng.randbytes(n));
            stream(cx, &data)?
        }
        "biq-unread" => {
            // The default of Python's ctx.get is drawn whether or not it is used.
            let default = cx.rng.randrange_to(4);
            let (count, total) = cx.ctx.get::<IntListStream>().map_or((default, 0), |s| (s.0, s.1));
            let e = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(UNREAD_EDGES + 2),
            };
            let v = if e < UNREAD_EDGES {
                [0, 3, 4, 7, 8, 8 + 4 * (count / 2) + 2, total - 1, total, total + 4][e as usize]
            } else if e == UNREAD_EDGES {
                cx.rng.getrandbits(32)
            } else {
                cx.rng.randrange_to(total + 8)
            };
            place(cx.rng, cx.lay, cx.st, &i32le(v.max(0)))?
        }
        base => {
            // The streams' readers allocate their records' lists and arrays unchecked.
            cx.ctx.allocations_hold = true;
            let data = if matches!(base, "unit-types-stream" | "terrains-stream") {
                let old_actions = cx.ctx.get::<OldActions>().is_some_and(|o| o.0);
                section_data(cx.rng, base, edge, old_actions)
            } else {
                record_stream_data(cx.rng, base, edge)
            };
            stream(cx, &data)?
        }
    };
    Ok(Val::Int(a))
}

fn stream(cx: &mut Cx, data: &[u8]) -> Result<i64, GenError> {
    let w = cx.world.as_deref().expect("a stream's kind has the stdio world");
    files::read_stream(cx.rng, cx.lay, cx.st, w, data, None)
}

pub fn module() -> Module {
    Module {
        name: "rules",
        kinds: vec![
            KindDecl::new("unit-type", UNIT_EDGES.len() as i64),
            KindDecl::new("int-list", LIST_EDGES.len() as i64),
            KindDecl::new("terrain", TERRAIN_EDGES.len() as i64),
            KindDecl::new("unit-type-stream", unit_record_edges().len() as i64 + 2).files(),
            KindDecl::new("terrain-stream", terrain_record_edges().len() as i64 + 2).files(),
            KindDecl::new("resource-stream", resource_record_edges().len() as i64 + 2).files(),
            KindDecl::new("int-list-stream", INT_LIST_COUNTS.len() as i64).files(),
            KindDecl::new("biq-unread", UNREAD_EDGES),
            KindDecl::new("unit-types-stream", UNIT_SECTION_EDGES.len() as i64).files(),
            KindDecl::new("terrains-stream", TERRAIN_SECTION_EDGES.len() as i64).files(),
            KindDecl::new("rules-scenario", SCENARIO_EDGES as i64),
        ],
        numeric: vec![("record-count", &RECORD_COUNT_EDGES), ("resource-count", &RESOURCE_COUNT_EDGES)],
        numeric_fn: Some(numeric),
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
