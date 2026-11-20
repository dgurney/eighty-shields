//! The states for the scenario's records of group 2 (civ3/game/biq/): their records
//! in a file, as a stream of the stdio world reads them, the scenario's arrays of them, and
//! records in memory with lists of their own:
//!
//! - biq-tech: a constructed TECH record, including the heap bytes its init leaves intact and
//!   a short read can retain;
//! - biq-length: the count of a record's own array, for the setters that allocate it, as their
//!   readers pass them a count of a file the editor wrote: none to a few, mostly, and up to
//!   0x100 (README.md, "Reachable states": the setters allocate for any count unchecked and
//!   fill as many elements, which a negative count, or one whose size overflows, writes past,
//!   as the original does);
//! - biq-government: a real scenario's record as its reader leaves it, with its relations;
//! - biq-civilization: a record whose lists are null, the record's own or borrowed, with their
//!   counts; the source of an assignment (biq-civilization-source) also has a vtable of
//!   callbacks for its getters, those of texts returning the record itself;
//! - biq-flavors: FLAV's object, its vector of flavours null or a block of them, as many as its
//!   count or fewer or more (FLAVOR_EDGES), each flavour's relations null or a block of ints as
//!   many as its count or more;
//!   biq-flavors:read is one as the reset and the reader leave it: as many flavours as its count,
//!   each with as many relations;
//! - biq-flavor: a flavour of such a vector, or (biq-flavor:default) the default one that the
//!   vector's callers insert copies of; flavor-vector, the object's vector as its callers have
//!   it, with flavor-vector-last, flavor-vector-pos and flavor-count, the places and the count
//!   they pass; biq-flavors-new, the block that the scenario's
//!   constructor makes FLAV's object in (0x00595a70: new of 0x1c bytes), which its constructor
//!   sets;
//! - flav-stream and flav-stream:one: a stream that reads FLAV's section after its tag (the
//!   version and count, then each flavour) or one flavour's record, mostly of version 1, cut
//!   short now and then;
//! - biq-scenario:<tag>: the scenario's fields that the section's resize and reader use, the
//!   rest of it unmapped, with the section's array (null, or one or two records, a government's
//!   with a callback for its deleting destructor) and the scenario's version around the bounds
//!   the buildings' reader compares it with;
//! - biq-stream:<tag> and biq-stream:<tag>-section: a stream that reads a file of one record of
//!   the section, or of the section (its tag, count and records), each record whole, cut short
//!   at and inside a field, longer than its fields, or past the end of the file, of each
//!   format, with lists that fit or not.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{DATA, DATA_SIZE, FIXED_SLOTS_END, GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen_checks::real_biq;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files;
use civ3_gen_world::world::{CIVILIZATION, CIVILIZATION_LISTS, GOVERNMENT, GOVERNMENT_RELATION};
use std::sync::OnceLock;

const TAGS: [&str; 5] = ["BLDG", "TECH", "CTZN", "GOVT", "RACE"];
// The scenario's count and array of each section, and the window of its fields that the code
// uses: the counts, the defaults and the version.
fn count_field(tag: &str) -> i64 {
    match tag {
        "BLDG" => 0x878,
        "CTZN" => 0x880,
        "GOVT" => 0x8A0,
        "RACE" => 0x8AC,
        _ => 0x8B4,
    }
}
fn array_field(tag: &str) -> i64 {
    match tag {
        "BLDG" => 0xBA4,
        "CTZN" => 0xBA8,
        "GOVT" => 0x3CD0,
        "RACE" => 0x3CC8,
        _ => 0x3E18,
    }
}
const WINDOW: (i64, i64) = (0x848, 0x8E0);
const VERSION_MAJOR: i64 = 0x8D8;
const VERSION_MINOR: i64 = 0x8DC;
// Versions (major, minor) around 2.08 and 11.18, the game's 12.8 and 4.00: files the loader
// takes, whose major is 2 to 12 (scenario_load_file, 0x00594290).
const VERSIONS: [(i64, i64); 10] = [(12, 8), (2, 7), (2, 8), (2, 9), (11, 17), (11, 18), (11, 19), (4, 0), (2, 0), (12, 0)];

const RECORD_EDGES: i64 = 3;
// The governments' vtable, and edge states of as many records.
const GOVERNMENT_VTABLE: i64 = 0x00665454;
const GOVERNMENT_EDGES: i64 = 8;
const LENGTH_EDGES: [i64; 8] = [0, 1, 2, 3, 5, 8, 0x20, 0x100];
// The index of a RACE record's id among its fields (fields()).
const RACE_ID: usize = 16;
// The record's length by the format's edge cases.
#[derive(Clone, Copy, PartialEq)]
enum Length {
    Whole,
    AtField,
    InField,
    Longer,
    PastEnd,
}
const LENGTHS: [Length; 5] = [Length::Whole, Length::AtField, Length::InField, Length::Longer, Length::PastEnd];
const STREAM_EDGES: usize = LENGTHS.len() * 3;
// FLAV's object: its count and its vector's (capacity, size) in flavours, or None for no block:
// as many as the count, none, fewer (which the write erases) and more (which it inserts, into
// the block or a new one).
const FLAVOR_EDGES: [(i64, Option<(i64, i64)>); 8] = [
    (7, Some((7, 7))),
    (0, None),
    (0, Some((0, 0))),
    (1, Some((1, 1))),
    (2, Some((3, 3))),
    (3, Some((2, 2))),
    (3, Some((4, 1))),
    (2, None),
];
pub const FLAVOR_SIZE: i64 = 0x118;
pub const FLAVOR_RELATIONS: usize = 0x108;
// The getters of a civilization that an assignment calls: texts, which the callback answers
// with the record itself, and the free techs.
const SOURCE_GUESTS: [(&str, Option<i64>); 6] = [
    ("getter", Some(0x08)),
    ("getter", Some(0x0C)),
    ("getter", Some(0x10)),
    ("getter", Some(0x14)),
    ("getter", Some(0x18)),
    ("civ_free_tech", Some(0x1C)),
];
// The deleting destructor of a government of an old array.
const GOVERNMENT_GUESTS: [(&str, Option<i64>); 1] = [("thiscall1", Some(0x00))];

/// One of `options`, or `dword`.
fn one_or_dword(rng: &mut Random, options: &[i64]) -> i64 {
    let i = rng.randrange_to(options.len() as i64 + 1) as usize;
    if i < options.len() { options[i] } else { dword(rng) }
}

fn dword(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.15 {
        0
    } else if r < 0.3 {
        M32
    } else if r < 0.6 {
        rng.randrange(-4, 100) & M32
    } else {
        rng.getrandbits(32)
    }
}

/// A field of n bytes: a name and NULs, or now and then without a NUL.
pub fn text(rng: &mut Random, n: usize) -> Vec<u8> {
    if rng.random() < 0.1 {
        return rng.randbytes(n);
    }
    let k = rng.randrange_to(n as i64) as usize;
    let mut s: Vec<u8> = (0..k).map(|_| rng.choice(b"abcdefXYZ _")).collect();
    s.resize(n, 0);
    s
}

fn d(v: i64) -> Vec<u8> {
    (v as u32).to_le_bytes().to_vec()
}

fn place_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &[u8]) -> Result<i64, GenError> {
    let a = lay.place(rng, data.len() as i64, 0)?;
    st.write(a, data);
    Ok(a)
}

fn names(rng: &mut Random, lay: &mut Layout, st: &mut State, n: i64, size: i64) -> Result<i64, GenError> {
    let a = lay.place(rng, (n * size).max(4), 0)?;
    let all: Vec<u8> = (0..n).flat_map(|_| text(rng, size as usize)).collect();
    st.write(a, &all);
    Ok(a)
}

/// A government record as its reader leaves it, with the vtable at `vtable` (the image's,
/// relocated).
fn government(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, vtable: i64) -> Result<i64, GenError> {
    let data = government_bytes(rng, lay, st, edge, vtable)?;
    let obj = lay.place(rng, data.len() as i64, 0)?;
    st.write_sparse(obj, &data);
    Ok(obj)
}

/// The install's GOVT records that are whole: their fields and relations.
fn real_governments() -> &'static [(Vec<u8>, Vec<u8>)] {
    static RECORDS: OnceLock<Vec<(Vec<u8>, Vec<u8>)>> = OnceLock::new();
    RECORDS.get_or_init(|| real_biq::file_records("GOVT").iter().filter_map(|r| real_biq::government(r)).collect())
}

/// The bytes of government()'s record that it sets, its relations placed: a real scenario's
/// record (real_biq), with the vtable its constructor sets (`vtable`, or the image's for 0) and
/// the relations its reader allocates. Every call of set_relations allocates, so none is
/// borrowed, and the reader allocates for the count it reads, so none is null where it counts
/// some.
pub fn government_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, vtable: i64) -> Result<Sparse, GenError> {
    let g = GOVERNMENT;
    let mut data = Sparse::new(g.size as usize);
    // Writers serialize these fields too. Leaving them to the fill can copy just one unwritten
    // dword where another allocation overlaps the old scenario's records, too little for the
    // copy check to recognize.
    let recs = real_governments();
    assert!(!recs.is_empty(), "the install's scenarios have no GOVT records");
    let (fields, relations) = match edge {
        Some(e) => &recs[e % recs.len()],
        None => rng.choice_ref(recs),
    };
    data.put(0, fields);
    g.set(&mut data, "vtable", if vtable != 0 { vtable } else { GOVERNMENT_VTABLE });
    let n = relations.len() as i64 / GOVERNMENT_RELATION;
    let at = if n != 0 { place_bytes(rng, lay, st, relations)? } else { 0 };
    g.set(&mut data, "relations", at);
    g.set(&mut data, "relation_count", n);
    g.set(&mut data, "relations_borrowed", 0);
    Ok(data)
}

/// A civilization record: texts and random numbers, its lists null, of its own or borrowed (the
/// edge cases: each kind for all three lists), with names.
fn civilization(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, vtable: Option<i64>, written: bool) -> Result<i64, GenError> {
    // The scenario's records, which the writer writes, borrow no list.
    let edge = if written && edge == Some(2) { Some(0) } else { edge };
    let data = civilization_bytes(rng, lay, st, edge, vtable)?;
    let obj = lay.place(rng, data.len() as i64, 0)?;
    st.write_sparse(obj, &data);
    let c = CIVILIZATION;
    for (_, borrowed, _, _) in CIVILIZATION_LISTS {
        if c.f(borrowed).get(&data, 0) != 0 {
            st.mark_reached(
                Where::Address(obj + c.offset(borrowed, 0)),
                Placed("race-borrowed-lists"),
                4,
            );
        }
    }
    Ok(obj)
}

/// The bytes of civilization()'s record that it sets, its lists placed. With no `vtable`, one
/// of random words, as nothing these tests run calls it (the games' records have the
/// constructor's).
pub fn civilization_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, vtable: Option<i64>) -> Result<Sparse, GenError> {
    let c = CIVILIZATION;
    let mut data = Sparse::new(c.size as usize);
    // A real scenario's record as its reader leaves it (real_biq), whose texts a copy reads up
    // to their NULs; in the random states its own lists, at most a few names of each.
    let real = crate::rules::real_record(rng, "RACE", real_biq::civilization);
    if let Some(r) = &real {
        data.put(0, &r.0);
    } else {
        let words: Vec<u8> = (0..c.size / 4).flat_map(|_| d(dword(rng))).collect();
        data.put(0, &words);
        for field in ["leader_name", "leader_title", "civilopedia", "adjective", "name", "noun"] {
            let f = c.f(field);
            data.put(f.off as usize, &text(rng, f.n as usize));
        }
        for field in ["forward_animations", "reverse_animations"] {
            let all: Vec<u8> = (0..4).flat_map(|_| text(rng, 0x104)).collect();
            data.put(c.offset(field, 0) as usize, &all);
        }
    }
    let vtable = match vtable {
        Some(v) => v,
        None => {
            let words = rng.randbytes(0x20);
            place_bytes(rng, lay, st, &words)?
        }
    };
    if let (Some(r), None) = (&real, edge) {
        for ((names_field, borrowed, counted, size), names_) in CIVILIZATION_LISTS.into_iter().zip(&r.1) {
            let held = names_.len() as i64 / size;
            let n = held.min(rng.randrange(1, 5));
            let at = if n != 0 { place_bytes(rng, lay, st, &names_[..(n * size) as usize])? } else { 0 };
            c.set(&mut data, names_field, at);
            c.set(&mut data, counted, n);
            c.set(&mut data, borrowed, 0);
        }
        c.set(&mut data, "vtable", vtable);
        return Ok(data);
    }
    for (names_field, borrowed, counted, size) in CIVILIZATION_LISTS {
        let e = match edge {
            Some(e) => e,
            None => rng.choices_weighted(&[0usize, 1, 2], &[1.0, 3.0, 1.0], 1)[0],
        };
        let n = rng.randrange(1, 4);
        // None, or of its own; borrowed only where none, as the readers' clean-up of a local
        // record leaves it (set_*(0, borrowed 1), coverage_table.rs: no caller borrows a
        // list it has).
        let at = if e == 1 { names(rng, lay, st, n, size)? } else { 0 };
        c.set(&mut data, names_field, at);
        // A null list has no count: only a failed allocation leaves one, and the reader
        // allocates its lists unchecked.
        c.set(&mut data, counted, if e == 1 { n } else { 0 });
        c.set(&mut data, borrowed, (e == 2) as i64);
    }
    // -2 to 2, to which assign clamps it.
    c.set(&mut data, "aggression", rng.choice(&[-2, -1, 0, 1, 2]));
    c.set(&mut data, "vtable", vtable);
    Ok(data)
}

/// A flavour: its version (mostly 1), a name, and its relations, null with a count of 0 or
/// less, or a block of ints with a count up to it; or, `as_read`, `as_read` relations, as the
/// reset and the reader make them.
fn flavor(rng: &mut Random, lay: &mut Layout, st: &mut State, as_read: Option<i64>) -> Result<Vec<u8>, GenError> {
    let version = if rng.random() < 0.8 { 1 } else { dword(rng) };
    let mut out = d(version);
    out.extend(text(rng, 0x100));
    out.resize(FLAVOR_SIZE as usize, 0);
    let (n, first, last, end);
    if let Some(count) = as_read {
        let at = lay.place(rng, 4 * count.max(1), 0)?;
        let ints: Vec<u8> = (0..count.max(1)).flat_map(|_| d(one_or_dword(rng, &[50, 100]))).collect();
        st.write(at, &ints);
        (first, last, end) = (at, at + 4 * count, at + 4 * count);
        n = count;
    } else if rng.random() < 0.85 {
        let capacity = rng.randrange_to(9);
        let size = if rng.random() < 0.7 { capacity } else { rng.randrange_to(capacity + 1) };
        let at = lay.place(rng, 4 * capacity.max(1), 0)?;
        let ints: Vec<u8> = (0..capacity.max(1))
            .flat_map(|_| {
                d(one_or_dword(rng, &[50, 100]))
            })
            .collect();
        st.write(at, &ints);
        (first, last, end) = (at, at + 4 * size, at + 4 * capacity);
        n = if rng.random() < 0.8 { size } else { rng.choice(&[0, capacity, M32]) };
    } else {
        n = rng.choice(&[0, 0, M32]);
        (first, last, end) = (0, 0, 0);
    }
    out[0x104..0x108].copy_from_slice(&d(n));
    out[FLAVOR_RELATIONS] = rng.getrandbits(8) as u8;
    let vector = [d(first), d(last), d(end)].concat();
    out[FLAVOR_RELATIONS + 4..FLAVOR_RELATIONS + 0x10].copy_from_slice(&vector);
    Ok(out)
}

/// FLAV's object (FLAVOR_EDGES): a vtable that nothing calls, a version, the count and the
/// vector of flavours; `as_read`, as many as the count, as the reset and the reader leave it.
pub fn flavors(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, as_read: bool) -> Result<i64, GenError> {
    let (count_, state) = match edge {
        Some(e) => FLAVOR_EDGES[e],
        None => {
            let capacity = rng.randrange_to(5);
            let state = if rng.random() < 0.1 {
                None
            } else {
                Some((capacity, if rng.random() < 0.7 { capacity } else { rng.randrange_to(capacity + 1) }))
            };
            let count_ = if as_read || rng.random() < 0.7 { state.map_or(0, |s| s.1) } else { rng.randrange_to(5) };
            (count_, state)
        }
    };
    let count_ = if as_read { state.map_or(0, |s| s.1) } else { count_ };
    let (first, last, end) = match state {
        None => (0, 0, 0),
        Some((capacity, size)) => {
            let first = lay.place(rng, FLAVOR_SIZE * capacity.max(1), 0)?;
            let mut all = Vec::with_capacity((FLAVOR_SIZE * capacity.max(1)) as usize);
            for _ in 0..capacity.max(1) {
                all.extend(flavor(rng, lay, st, as_read.then_some(count_))?);
            }
            st.write(first, &all);
            (first, first + FLAVOR_SIZE * size, first + FLAVOR_SIZE * capacity)
        }
    };
    let obj = lay.place(rng, 0x1C, 0)?;
    // The vtable and the vector's allocator byte the driver's fill.
    let version = if rng.random() < 0.9 { 1 } else { dword(rng) };
    st.write(obj + 4, &[d(version), d(count_)].concat());
    st.write(obj + 0x10, &[d(first), d(last), d(end)].concat());
    Ok(obj)
}

#[derive(Clone, Copy)]
struct FlavorVec {
    first: i64,
    last: i64,
}

/// A flavour's record: its version, mostly 1, its name, its count of relations and as many,
/// 50 and 100 mostly (the editor's); and FLAV's section after its tag, the version and count
/// and as many flavours. Not made: counts past a few, which the readers make as many
/// flavours and relations of unchecked, allocating for them (the original's insert takes the
/// count as it is), beyond what the tester's heap holds.
fn flavor_record(rng: &mut Random) -> Vec<u8> {
    let mut out = d(if rng.random() < 0.9 { 1 } else { dword(rng) });
    out.extend(text(rng, 0x100));
    let n = if rng.random() < 0.8 { rng.randrange_to(9) } else { rng.choice(&[0, 7, 9]) };
    out.extend(d(n));
    for _ in 0..n {
        out.extend(d(one_or_dword(rng, &[50, 100])));
    }
    out
}
const FLAV_COUNTS: [i64; 4] = [7, 0, 1, 3];
fn flav_stream(rng: &mut Random, one: bool, edge: Option<usize>) -> Vec<u8> {
    let mut out = if one {
        flavor_record(rng)
    } else {
        let n = match edge {
            Some(e) => FLAV_COUNTS[e],
            None => rng.choice(&[0, 1, 2, 3, 7, 7, 8]),
        };
        let mut out = d(if rng.random() < 0.9 { 1 } else { dword(rng) });
        out.extend(d(n));
        for _ in 0..n {
            out.extend(flavor_record(rng));
        }
        out
    };
    // A file cut short now and then, which a read past its end leaves as it was.
    if rng.random() < 0.1 && !out.is_empty() {
        let k = rng.randrange_to(out.len() as i64) as usize;
        out.truncate(k);
    }
    out
}

/// The scenario's fields that the section's code uses, at `this` and the window's and the
/// array's offsets, the rest of it in other data or unmapped; with an old array (none, one or
/// two records) and a version.
fn scenario(rng: &mut Random, lay: &mut Layout, st: &mut State, tag: &str, edge: Option<usize>, vtable: i64) -> Result<i64, GenError> {
    // The old array's count, as its last reading left it (a count without its array only where
    // an allocation failed, which the game meets only out of memory).
    let old = rng.randrange_to(3);
    let array = if old == 0 {
        0
    } else if tag == "GOVT" {
        // After the array's count; a government's deleting destructor is a callback.
        let block = lay.place(rng, 4 + 0x20, 0)?;
        st.write(block, &[d(old), d(vtable)].concat());
        block + 4
    } else if tag == "RACE" {
        // A civilization's deleting destructor is the record's own.
        let size = CIVILIZATION.size;
        let block = lay.place(rng, 4 + old * size, 0)?;
        st.write(block, &d(old));
        for k in 0..old {
            let record = record_bytes(rng, lay, st)?;
            st.write_sparse(block + 4 + k * size, &record);
        }
        block + 4
    } else {
        lay.place(rng, 0x20, 0)?
    };
    let (major, minor) = match edge {
        Some(e) => VERSIONS[e],
        None if rng.random() < 0.6 => rng.choice(&VERSIONS),
        None => {
            let major = rng.randrange(2, 13);
            (major, rng.randrange_to(100))
        }
    };
    let mut found = None;
    for _ in 0..10000 {
        // Past the tester's fixed slots, which would be its first fields.
        let this = (DATA + rng.randrange(FIXED_SLOTS_END, DATA_SIZE - 0x4000)) & !3;
        // Its start too, so that no other object is where it starts (which the range check
        // would take for its first fields).
        let spans = [(this, this + 4), (this + WINDOW.0, this + WINDOW.1), (this + array_field(tag), this + array_field(tag) + 4)];
        if spans.iter().all(|(lo, hi)| lay.free(*lo, *hi) && DATA <= *lo && *hi <= DATA + DATA_SIZE) {
            found = Some((this, spans));
            break;
        }
    }
    let Some((this, spans)) = found else {
        return Err(GenError::Invalid("no room in the data region for the scenario's fields".to_owned()));
    };
    for (lo, hi) in spans {
        lay.push_span((lo, hi));
        // The scenario is those spans alone (ranges::check's parts).
        st.parts.push(vec![lo, hi]);
    }
    let mut window = Sparse::new((WINDOW.1 - WINDOW.0) as usize);
    for (off, v) in [(count_field(tag), old), (VERSION_MAJOR, major), (VERSION_MINOR, minor)] {
        window.put_u32((off - WINDOW.0) as usize, v);
    }
    st.write_sparse(this + WINDOW.0, &window);
    st.write(this + array_field(tag), &d(array));
    Ok(this)
}

/// A civilization of an old array, whose destructor frees its lists: the bytes it sets.
fn record_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State) -> Result<Sparse, GenError> {
    let c = CIVILIZATION;
    let mut data = Sparse::new(c.size as usize);
    // Its lists as a reading leaves them, its own (or none) or borrowed, with their counts.
    for (names_field, borrowed, counted, size) in CIVILIZATION_LISTS {
        let own = rng.random() < 0.6;
        let n = if own { rng.randrange(1, 4) } else { 0 };
        let at = if own { names(rng, lay, st, n, size)? } else { 0 };
        c.set(&mut data, names_field, at);
        c.set(&mut data, counted, n);
        let v = if own { 0 } else { rng.choice(&[0, 1]) };
        c.set(&mut data, borrowed, v);
    }
    Ok(data)
}

fn join(dwords: &[Vec<u8>]) -> Vec<u8> {
    dwords.concat()
}

/// The record's fields as the file has them, `case` (0 to 2) choosing the format: the current
/// one, 0 (older, converted), or another; RACE's `assigned` by its section's reader.
pub fn fields(rng: &mut Random, tag: &str, case: usize, assigned: bool) -> Vec<Vec<u8>> {
    let dw: Vec<Vec<u8>> = (0..40).map(|_| d(dword(rng))).collect();
    match tag {
        "BLDG" => {
            let mut out = vec![text(rng, 0x40), text(rng, 0x20), text(rng, 0x20)];
            // The spaceship part (the 22nd dword) around the -1 that the section's reader
            // makes of one below it.
            for (k, w) in dw[..24].iter().enumerate() {
                if k == 21 {
                    out.push(d(one_or_dword(rng, &[-1, -2, -0x80000000, 0, 3])));
                } else {
                    out.push(w.clone());
                }
            }
            out.push(join(&dw[24..26]));
            out.extend((0..4).map(|_| d(rng.getrandbits(32))));
            out.push(dw[26].clone());
            out.push(dw[27].clone());
            out.push(d(match case {
                0 => 4,
                1 => 0,
                _ => match rng.randrange_to(6) {
                    5 => rng.getrandbits(32),
                    i => [1, 2, 3, 5, -1][i as usize],
                },
            }));
            out.push(dw[28].clone());
            out.push(dw[29].clone());
            out
        }
        "TECH" => {
            let mut out = vec![text(rng, 0x20), text(rng, 0x20)];
            out.extend_from_slice(&dw[..5]);
            out.push(join(&dw[5..9]));
            out.push(d(rng.getrandbits(32)));
            out.push(d(rng.getrandbits(32)));
            out.push(d(match case {
                0 => 1,
                1 => 0,
                _ => match rng.randrange_to(3) {
                    0 => 2,
                    1 => -1,
                    _ => rng.getrandbits(32),
                },
            }));
            out
        }
        "CTZN" => {
            let mut out = vec![d(one_or_dword(rng, &[0, 1])), text(rng, 0x20), text(rng, 0x20), text(rng, 0x20)];
            out.push(dw[0].clone());
            out.push(join(&dw[1..4]));
            out.push(dw[4].clone());
            out.push(dw[5].clone());
            out
        }
        "GOVT" => {
            let first = rng.randrange(1, 9);
            let other = rng.choice(&[0, 1, 12, M32, 0x80000000]);
            let n = [first, 0, other][case];
            let relations = if n < 0x100 { rng.randbytes(12 * n as usize) } else { Vec::new() };
            let mut out = dw[..6].to_vec();
            out.extend([text(rng, 0x40), text(rng, 0x20), rng.randbytes(0x100)]);
            out.extend_from_slice(&dw[6..10]);
            out.push(d(n));
            out.push(relations);
            out.extend_from_slice(&dw[10..18]);
            out.extend([join(&dw[18..21]), join(&dw[21..26]), dw[26].clone(), dw[27].clone(), dw[28].clone()]);
            out
        }
        _ => {
            // RACE: the lists, each of a count and its names (a negative count's allocation
            // fails, which the reader skips, but not in a record that the section's reader
            // assigns, which copies from the null names, as the original does).
            let mut lists = Vec::with_capacity(3);
            for size in [24, 32, 32] {
                let first = rng.randrange(0, 4);
                let other: i64 = if assigned { rng.choice(&[1, 5]) } else { rng.choice(&[1, 5, M32]) };
                let n = [first, 0, other][case];
                let all: Vec<u8> = (0..if n < 0x100 { n } else { 0 }).flat_map(|_| text(rng, size)).collect();
                lists.push((d(n), all));
            }
            let mut out = vec![
                lists[0].0.clone(),
                lists[0].1.clone(),
                lists[1].0.clone(),
                lists[1].1.clone(),
                text(rng, 0x20),
                text(rng, 0x18),
                text(rng, 0x20),
                text(rng, 0x28),
                text(rng, 0x28),
                text(rng, 0x28),
                rng.randbytes(0x410),
                rng.randbytes(0x410),
            ];
            out.extend_from_slice(&dw[..3]);
            out.push(d(rng.choice(&[-3, -2, 0, 2, 5])));
            out.push(d(0));
            out.extend_from_slice(&dw[5..9]);
            out.push(join(&dw[9..13]));
            out.push(d(rng.getrandbits(32)));
            out.extend_from_slice(&dw[13..19]);
            let any = rng.getrandbits(32);
            let other = rng.choice(&[3, 1, any]);
            out.push(d([2, 0, other][case]));
            out.push(dw[19].clone());
            out.push(lists[2].0.clone());
            out.push(lists[2].1.clone());
            out
        }
    }
}

fn sum_lengths(fields: &[Vec<u8>]) -> usize {
    fields.iter().map(Vec::len).sum()
}

/// A record of the section, its length and its fields, cut or extended as edge (STREAM_EDGES)
/// says; the file may end inside it (Length::PastEnd), which the caller sees in the length being
/// larger than what follows. A RACE record of a section (`rid`) has its id, which the section's
/// reader assigns the record by: it is cut only after it, as a file of an older version is
/// (README.md, "Reachable states": an id left unread is what the reader's frame held, through
/// which it assigns anywhere).
fn record(rng: &mut Random, tag: &str, edge: Option<usize>, rid: Option<i64>, last: bool) -> Vec<u8> {
    let case = match edge {
        Some(e) => e % 3,
        None => rng.choices_weighted(&[0usize, 1, 2], &[6.0, 2.0, 1.0], 1)[0],
    };
    let how = match edge {
        Some(e) => LENGTHS[e / 3],
        None => rng.choices_weighted(&LENGTHS, &[6.0, 2.0, 2.0, 1.0, 1.0], 1)[0],
    };
    let mut out = fields(rng, tag, case, rid.is_some());
    let mut first = 0;
    if let (true, Some(rid)) = (tag == "RACE", rid) {
        // The id, the fifth dword after the animations.
        out[RACE_ID] = d(rid);
        first = RACE_ID + 1;
    }
    let mut body = out.concat();
    let mut length = body.len();
    match how {
        Length::AtField => {
            let k = rng.randrange(first as i64, out.len() as i64) as usize;
            length = sum_lengths(&out[..k]);
        }
        Length::InField => {
            // The reader skips a field that the rest of the length cannot hold and reads the
            // next from its bytes: before a count (counts()), a count of the file's other bytes,
            // which it allocates for unchecked. Old files' records are shorter at a field; the
            // cuts inside one are of those after the counts.
            let k = rng.randrange(first as i64, out.len() as i64) as usize;
            let mut inside = if out[k].len() > 1 { rng.randrange(1, out[k].len() as i64) as usize } else { 0 };
            if counts(tag, out.len()).iter().any(|c| *c > k) {
                inside = 0;
            }
            length = sum_lengths(&out[..k]) + inside;
        }
        Length::Longer => {
            let n = rng.randrange(1, 9) as usize;
            body.extend(rng.randbytes(n));
            length = body.len();
        }
        Length::Whole | Length::PastEnd => {}
    }
    let mut data = d(length as i64);
    data.extend_from_slice(&body[..length]);
    // Only the file's last record can go past its end: the file goes on after the others, with
    // their fields.
    if how == Length::PastEnd && last {
        let low = (4 + sum_lengths(&out[..first])).min(data.len());
        data.truncate(rng.randrange(low as i64, data.len() as i64 + 1) as usize);
        // Not inside a count: a read of part of it keeps the bytes of the count before it above
        // those it read, a count that no file has.
        for c in counts(tag, out.len()) {
            let at = 4 + sum_lengths(&out[..c]);
            if at < data.len() && data.len() < at + 4 {
                data.truncate(at);
            }
        }
    }
    data
}

/// The indices among a record's n fields (fields()) of the counts its reader allocates for.
fn counts(tag: &str, n: usize) -> Vec<usize> {
    match tag {
        "GOVT" => vec![13],
        "RACE" => vec![0, 2, n - 2],
        _ => Vec::new(),
    }
}

/// The section: its tag (or another), its count and its records; each record of RACE names an
/// id, mostly its own. Not made: more than RACE's 32 records, whose array the tester's heap does
/// not hold, and ids that the reader assigns past its array (the count, or negative), which the
/// original writes through unchecked, on a file no editor wrote (README.md, "Reachable states").
fn section(rng: &mut Random, tag: &str, edge: Option<usize>) -> Vec<u8> {
    const COUNTS: [i64; 5] = [0, 1, 2, 3, M32];
    let n = match edge {
        Some(e) => COUNTS[e % 5],
        None => rng.choices_weighted(&COUNTS, &[1.0, 4.0, 3.0, 2.0, 1.0], 1)[0],
    };
    let mut out = if rng.random() < 0.9 { tag.as_bytes().to_vec() } else { rng.randbytes(4) };
    out.extend(d(n));
    let count_ = if n < 0x100 { n } else { 0 };
    let mut starts = vec![out.len()];
    for k in 0..count_ {
        // Mostly its own id, so that most states assign each record; now and then another's, or
        // one above the count, which the reader assigns to the first record.
        let rid = (tag == "RACE").then(|| rng.choices_weighted(&[k, 0, count_ + 1, 40], &[12.0, 2.0, 1.0, 1.0], 1)[0]);
        let data = record(rng, tag, if k == 0 { edge } else { None }, rid, k == count_ - 1);
        out.extend_from_slice(&data);
        if k != count_ - 1 {
            // Only the last record ends before its length: the next starts where the length
            // says.
            let end = 4 + u32::from_le_bytes([data[0], data[1], data[2], data[3]]) as usize;
            out.extend(rng.randbytes(end.saturating_sub(data.len())));
        }
        starts.push(out.len());
    }
    // A file that ends before its records: at one's start (inside one is each record's
    // Length::PastEnd), as a file cut anywhere else would have a record read its counts from part
    // of their bytes, which no file has.
    if rng.random() < 0.1 {
        out.truncate(rng.choice(&starts));
    }
    out
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let param = k.text.split_once(':').map_or("", |p| p.1);
    let a = match k.base {
        "biq-tech" => {
            // init sets the fields below, but leaves icon, flavours and format as the heap held
            // them. A short read can retain part of flavours.
            let mut data = [0u8; 0x74];
            data[4..13].copy_from_slice(b"Tech Name");
            data[0x48..0x4C].fill(0xFF);
            data[0x58..0x68].fill(0xFF);
            for at in [0x4C, 0x6C, 0x70] {
                data[at..at + 4].copy_from_slice(&cx.rng.randbytes(4));
            }
            place_bytes(cx.rng, cx.lay, cx.st, &data)?
        }
        "biq-length" => {
            // The setters allocate it unchecked.
            cx.ctx.allocations_hold = true;
            match edge {
                Some(e) => LENGTH_EDGES[e],
                None if cx.rng.random() < 0.85 => cx.rng.randrange_to(9),
                None => cx.rng.choice(&LENGTH_EDGES),
            }
        }
        // A record's lists are allocated unchecked: the game would crash where an allocation
        // failed.
        "biq-government" => {
            cx.ctx.allocations_hold = true;
            government(cx.rng, cx.lay, cx.st, edge, cx.ctx.government_vtable.unwrap_or(GOVERNMENT_VTABLE))?
        }
        // The scenario's array of governments as its resize makes it (new[] of them: their count in the
        // dword before them, 0x0059beb3) and the GOVT reader fills it, of one to a few records.
        "biq-governments" => {
            cx.ctx.allocations_hold = true;
            let n = match edge {
                Some(e) => [1, 2, 3][e % 3],
                None => cx.rng.randrange(1, 5),
            };
            let vtable = cx.ctx.government_vtable.unwrap_or(GOVERNMENT_VTABLE);
            let size = GOVERNMENT.size as i64;
            let a = cx.lay.place(cx.rng, 4 + size * n, 0)?;
            cx.st.write(a, &d(n));
            for k in 0..n {
                let data = government_bytes(cx.rng, cx.lay, cx.st, None, vtable)?;
                cx.st.write_sparse(a + 4 + size * k, &data);
            }
            a + 4
        }
        "biq-civilization" => {
            cx.ctx.allocations_hold = true;
            civilization(cx.rng, cx.lay, cx.st, edge, None, cx.ctx.function == "biq_civilization_write")?
        }
        "biq-flavors" => {
            // The writer's default flavour's relations, and the vectors it grows, are allocated
            // unchecked too, as are the reset's and the reader's.
            cx.ctx.allocations_hold = true;
            flavors(cx.rng, cx.lay, cx.st, edge, param == "read")?
        }
        "biq-flavor" if param == "default" => {
            // The default flavour that the reset, the reader and the write insert copies of: version
            // 1, no name and seven relations of 0 (flavor_set_defaults, 0x0052cac0, and the
            // reader's and the write's own), its allocator byte its frame's.
            let mut data = d(1);
            data.resize(FLAVOR_SIZE as usize, 0);
            data[0x104..0x108].copy_from_slice(&d(7));
            let at = place_bytes(cx.rng, cx.lay, cx.st, &[0; 28])?;
            data[FLAVOR_RELATIONS] = cx.rng.getrandbits(8) as u8;
            data[FLAVOR_RELATIONS + 4..FLAVOR_RELATIONS + 0x10].copy_from_slice(&[d(at), d(at + 28), d(at + 28)].concat());
            place_bytes(cx.rng, cx.lay, cx.st, &data)?
        }
        "biq-flavor" => {
            cx.ctx.allocations_hold = true;
            let data = flavor(cx.rng, cx.lay, cx.st, None)?;
            place_bytes(cx.rng, cx.lay, cx.st, &data)?
        }
        "flavor-vector" => {
            // FLAV's object's vector, as the insert's and the erase's callers have it (the reset,
            // the reader and the write): the erase's has flavours, as it erases those past the
            // count only where the vector has more.
            cx.ctx.allocations_hold = true;
            let erase = cx.ctx.function == "flavor_vector_erase";
            let mut edge = edge;
            loop {
                let obj = flavors(cx.rng, cx.lay, cx.st, edge, false)?;
                let first = cx.st.read_word32(obj + 0x10).unwrap_or(0);
                let last = cx.st.read_word32(obj + 0x14).unwrap_or(0);
                if !erase || last != first {
                    cx.ctx.set(FlavorVec { first, last });
                    break obj + 0xC;
                }
                edge = None;
            }
        }
        // The insert's place and the erase's end: the vector's last, where its callers insert and
        // to which they erase.
        "flavor-vector-last" => cx.ctx.get::<FlavorVec>().expect("a flavor-vector before it").last,
        // The erase's first: the count's flavour, of a count below the vector's size.
        "flavor-vector-pos" => {
            let v = *cx.ctx.get::<FlavorVec>().expect("a flavor-vector before it");
            let n = (v.last - v.first) / FLAVOR_SIZE;
            let k = match edge {
                Some(0) => 0,
                Some(_) => n - 1,
                None => cx.rng.randrange_to(n),
            };
            v.first + k * FLAVOR_SIZE
        }
        // The insert's count: the flavours that the callers' count has beyond the vector's size,
        // the reset's seven or a file's count, of which a few (flav_stream).
        "flavor-count" => match edge {
            Some(0) => 1,
            Some(_) => 7,
            None => cx.rng.randrange(1, 9),
        },
        "biq-flavors-new" => {
            cx.ctx.allocations_hold = true;
            let data = cx.rng.randbytes(0x1C);
            place_bytes(cx.rng, cx.lay, cx.st, &data)?
        }
        "flav-stream" => {
            let data = flav_stream(cx.rng, param == "one", edge);
            let w = cx.world.as_deref().expect("a stream's kind has the stdio world");
            files::read_stream(cx.rng, cx.lay, cx.st, w, &data, None)?
        }
        "biq-civilization-source" => {
            let mut words: Vec<i64> = (0..8).map(|_| cx.rng.getrandbits(32)).collect();
            for (g, o) in SOURCE_GUESTS {
                words[(o.unwrap() / 4) as usize] = cx.guests[g].entry();
            }
            let vtable = cx.lay.place(cx.rng, words.len() as i64 * 4, 0)?;
            cx.st.write(vtable, &words.iter().flat_map(|x| d(*x)).collect::<Vec<u8>>());
            civilization(cx.rng, cx.lay, cx.st, edge, Some(vtable), false)?
        }
        "biq-scenario" => {
            // Its resizes allocate the new array unchecked.
            cx.ctx.allocations_hold = true;
            let vtable = cx.lay.place(cx.rng, 4, 0)?;
            let first = if param == "GOVT" { cx.guests["thiscall1"].entry() } else { cx.rng.getrandbits(32) };
            cx.st.write(vtable, &d(first));
            scenario(cx.rng, cx.lay, cx.st, param, edge, vtable)?
        }
        _ => {
            // biq-stream. Its readers allocate the records' lists and the sections' arrays
            // unchecked.
            cx.ctx.allocations_hold = true;
            let (tag, whole) = param.split_once('-').unwrap_or((param, ""));
            let data = if whole.is_empty() { record(cx.rng, tag, edge, None, true) } else { section(cx.rng, tag, edge) };
            let w = cx.world.as_deref().expect("a stream's kind has the stdio world");
            files::read_stream(cx.rng, cx.lay, cx.st, w, &data, None)?
        }
    };
    Ok(Val::Int(a))
}

/// The callbacks a kind's values need, of a kind that `check` takes.
fn guests(text: &str) -> Vec<(&'static str, Option<i64>)> {
    check(text);
    let (base, param) = text.split_once(':').unwrap_or((text, ""));
    if base == "biq-civilization-source" {
        return SOURCE_GUESTS.to_vec();
    }
    if base == "biq-scenario" && param == "GOVT" {
        return GOVERNMENT_GUESTS.to_vec();
    }
    Vec::new()
}

/// Refuses a kind whose parameter is not one it takes, as overrides.toml's error.
fn check(text: &str) {
    let (base, param) = text.split_once(':').unwrap_or((text, ""));
    let (tag, whole) = param.split_once('-').unwrap_or((param, ""));
    let refused = match base {
        "biq-scenario" => !TAGS.contains(&param),
        "biq-stream" => !TAGS.contains(&tag) || !matches!(whole, "" | "section"),
        "biq-flavors" => !matches!(param, "" | "read"),
        "flav-stream" => !matches!(param, "" | "one"),
        "biq-flavor" => !matches!(param, "" | "default"),
        _ => !param.is_empty(),
    };
    assert!(!refused, "{text}");
}

pub fn module() -> Module {
    Module {
        name: "biq",
        kinds: vec![
            KindDecl::new("biq-length", LENGTH_EDGES.len() as i64).param(),
            KindDecl::new("biq-government", GOVERNMENT_EDGES).param(),
            KindDecl::new("biq-governments", 3),
            KindDecl::new("biq-tech", 1).param(),
            KindDecl::new("biq-civilization", RECORD_EDGES).param(),
            KindDecl::new("biq-civilization-source", RECORD_EDGES).param(),
            KindDecl::new("biq-flavors", FLAVOR_EDGES.len() as i64).param(),
            KindDecl::new("biq-flavor", 1).param(),
            KindDecl::new("flavor-vector", FLAVOR_EDGES.len() as i64),
            KindDecl::new("flavor-vector-last", 1),
            KindDecl::new("flavor-vector-pos", 2),
            KindDecl::new("flavor-count", 2),
            KindDecl::new("biq-flavors-new", 1),
            KindDecl::new("flav-stream", FLAV_COUNTS.len() as i64).files().param(),
            KindDecl::new("biq-scenario", VERSIONS.len() as i64).param(),
            KindDecl::new("biq-stream", STREAM_EDGES as i64).files().param(),
        ],
        kind_guests: Some(guests),
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
