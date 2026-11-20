//! The scenario's records for the states: the records of the other sections,
//! VER#'s and the GAME and RULE objects in memory (world.rs), the scenario object that the
//! sections' resize functions and readers work on, and BIQ files of records and sections on a
//! stream of the stdio world (files.rs), for their readers (civ3/game/biq/). The kinds
//! (README.md, "overrides"):
//!
//! - biq-record:<tag>: a record of a section whose memory is the file's fields
//!   (real_biq::simple_size), a real scenario's;
//! - biq-records:<tag>: conquests.biq's array of such records;
//! - biq-reset:<tag>: a map object's record (UNIT, CLNY, SLOC) as its reset leaves it, which
//!   its section's reader reads into;
//! - section-object:<record>: a record of `object` (or the GAME or RULE object) of random bytes,
//!   its arrays allocated with their counts (a few, or none for a count of 0, as the readers
//!   leave them);
//! - section-scenario: the scenario object as far as the RULE object (SCENARIO), of random
//!   bytes but the counts and arrays of the sections here, from none to a few records (real
//!   scenarios' where their memory is the file's fields, with the cultures' lowest ratio as a
//!   reading leaves it), the arrays of the map's sections with their count before them (new[]
//!   of objects with a destructor), and a version that is among the edge cases at each version
//!   the readers compare, or any of the files the loader takes (major 2 to 12);
//! - section-file:<record>[:section]: a stream of the stdio world reading from the start of a
//!   file of one record of the reader's format, or with `section` a section (tag, count and
//!   records): every field of the format, the record's length shorter at each field, longer,
//!   empty, and the file ending before it, and counts of arrays and sections at their edges (a
//!   section's records each ending where its length says, but for the last);
//! - record-tag, record-index: a tag that the scenario's record look-up is asked for (GOOD or
//!   TERR) and an index: -1, or below the section-scenario's count of it;
//! - section-version: a float version, as the loader passes the GAME reader: that of each of
//!   VERSIONS;
//! - section-labels (a global): the text labels' table, the pointers to the strings that TFRM's
//!   reader copies its added jobs' names from.

use crate::rules::real_record;
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen_checks::real_biq;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::files;
use civ3_gen_world::world::{Field, Struct};
use std::sync::OnceLock;

/// An item of a record's format in the file, as its reader reads it.
#[derive(Clone, Copy)]
pub enum Item {
    /// So many bytes.
    Bytes(usize),
    /// A dword.
    Dword,
    /// A count, by its key.
    Count(char),
    /// The array that a count counts, of elements of so many bytes.
    Array(char, usize),
}
use Item::{Array, Bytes, Count, Dword};

fn repeat(n: usize, out: &mut Vec<Item>) {
    out.extend(std::iter::repeat_n(Dword, n));
}

fn build_format(name: &str) -> Vec<Item> {
    let mut f = Vec::new();
    match name {
        "culture" => {
            f.push(Bytes(0x40));
            repeat(6, &mut f);
        }
        "difficulty" => {
            f.push(Bytes(0x40));
            repeat(14, &mut f);
        }
        "era" => f.extend([Bytes(0x40), Bytes(0x20), Bytes(0xA0), Dword, Dword]),
        "espionage" => f.extend([Bytes(0x80), Bytes(0x40), Bytes(0x20), Dword, Dword]),
        "experience" => f.extend([Bytes(0x20), Dword, Dword]),
        "worker_job" => f.extend([Bytes(0x20), Bytes(0x20), Dword, Dword, Bytes(8), Bytes(0x20)]),
        "world_size" => {
            f.extend([Dword, Dword, Bytes(0x18), Bytes(0x20)]);
            repeat(4, &mut f);
        }
        "leader" => {
            f.extend([Dword, Dword, Bytes(0x28), Count('u'), Array('u', 8), Dword, Count('t'), Array('t', 4)]);
            repeat(8, &mut f);
            f.push(Bytes(1));
        }
        "city" => f.extend([
            Bytes(1), Bytes(1), Bytes(0x18), Dword, Count('b'), Array('b', 4), Dword, Dword, Dword, Bytes(8), Dword, Dword, Dword,
        ]),
        "colony" => f.extend([Dword, Dword, Bytes(8), Dword]),
        "start_location" => f.extend([Dword, Dword, Bytes(8)]),
        "unit" => {
            f.push(Bytes(0x20));
            repeat(5, &mut f);
            f.extend([Bytes(8), Bytes(0x39), Dword]);
        }
        "rules" => {
            f.extend([Bytes(0x60), Count('p'), Array('p', 4)]);
            repeat(33, &mut f);
            f.extend([Bytes(12), Bytes(12), Dword, Count('c'), Array('c', 0x40)]);
            repeat(8, &mut f);
        }
        "version" => f.extend([Dword, Dword, Dword, Dword, Bytes(0x280), Bytes(0x40)]),
        // The map's sections (WCHR, WMAP, TILE, CONT), whose readers give the records on to the
        // map's readers, which the tests stub.
        "map" => f.push(Bytes(0x10)),
        // A landmass (CONT): land or water, and its tiles (continent_read).
        "continent" => f.extend([Dword, Dword]),
        // A tile (TILE, tile_read_biq): its rivers and territory, resource, art and old flags, its
        // camp's tribe, city, building and landmass, version, victory_location and unknown_24, flags
        // and unknown_34.
        "tile" => f.extend([
            Bytes(1), Bytes(1), Dword, Dword, Dword, Bytes(2), Bytes(2), Bytes(2), Bytes(2), Bytes(1), Bytes(2), Dword,
            Bytes(12), Dword,
        ]),
        // The world's settings and size (WCHR, world_characteristics_read): 13 dwords.
        "world_characteristics" => repeat(13, &mut f),
        // The map's fields (WMAP, world_map_read): the resources' counts, its fields from
        // largest_sea to the width, the start locations, the seed and the wrap flags.
        "world_map" => {
            f.extend([Count('g'), Array('g', 4)]);
            repeat(7, &mut f);
            f.extend([Bytes(0x80), Dword, Dword]);
        }
        "game" => {
            f.extend([Dword, Dword, Count('c'), Array('c', 4)]);
            repeat(12, &mut f);
            f.extend([Bytes(28), Bytes(28), Bytes(0x1450), Array('c', 4)]);
            repeat(13, &mut f);
            f.extend([Bytes(1), Bytes(0x500), Bytes(0x64), Dword, Bytes(0x104), Bytes(1)]);
            repeat(7, &mut f);
            f.extend([Bytes(0x104), Dword, Bytes(1), Dword, Bytes(1), Bytes(1), Dword, Dword, Dword, Dword, Dword]);
        }
        _ => panic!("no record format {name}"),
    }
    f
}

const FORMAT_NAMES: [&str; 20] = [
    "culture", "difficulty", "era", "espionage", "experience", "worker_job", "world_size", "leader", "city", "colony",
    "start_location", "unit", "rules", "version", "map", "game", "continent", "tile", "world_characteristics",
    "world_map",
];

/// FORMATS' entry of the record.
pub fn format(name: &str) -> &'static [Item] {
    static FORMATS: OnceLock<Vec<Vec<Item>>> = OnceLock::new();
    let all = FORMATS.get_or_init(|| FORMAT_NAMES.iter().map(|n| build_format(n)).collect());
    let k = FORMAT_NAMES.iter().position(|n| *n == name).unwrap_or_else(|| panic!("no record format {name}"));
    &all[k]
}

/// TAGS' entry of the record.
fn tag_of(name: &str) -> &'static str {
    match name {
        "culture" => "CULT",
        "difficulty" => "DIFF",
        "era" => "ERAS",
        "espionage" => "ESPN",
        "experience" => "EXPR",
        "worker_job" => "TFRM",
        "world_size" => "WSIZ",
        "leader" => "LEAD",
        "city" => "CITY",
        "colony" => "CLNY",
        "start_location" => "SLOC",
        "unit" => "UNIT",
        "rules" => "RULE",
        "game" => "GAME",
        "version" => "VER#",
        "map" => "TILE",
        "continent" => "CONT",
        "tile" => "TILE",
        "world_characteristics" => "WCHR",
        "world_map" => "WMAP",
        _ => panic!("no section of {name}"),
    }
}

// The counts the edge states give the arrays: none, one, a few and more than RULE's reader
// allocates, as the editor writes them (README.md, "Reachable states"). RULE's reader clamps its
// counts to what it allocates, so its records also have a negative count and one whose array's
// size overflows, which the others' readers allocate for unchecked and write past (the original
// crashes as they do, on a file no editor wrote).
const COUNT_EDGES: [i64; 4] = [0, 1, 3, 101];
const CLAMPED_COUNT_EDGES: [i64; 6] = [0, 1, 3, 101, M32, 0x40000001];
// A record's length as the edge states give it (before the cuts at each field): its own, longer
// (a byte, which the file doesn't hold, or 0x10, which it does), empty, odd, and the file ending a
// few bytes into it.
#[derive(Clone, Copy, PartialEq)]
enum LengthEdge {
    Full,
    Longer(usize),
    Empty,
    Odd,
    Eof,
}
const LENGTH_EDGES: [LengthEdge; 6] =
    [LengthEdge::Full, LengthEdge::Longer(1), LengthEdge::Longer(0x10), LengthEdge::Empty, LengthEdge::Odd, LengthEdge::Eof];
// The counts of a section's records, by its expected count: that, none, one, one more and too
// many (more than the array that TFRM's reader makes, which it only shows an error for, apart
// from its fix-up's 10). Not a negative one: the readers resize to it, which leaves no array, and
// then write their first record or their fix-ups' through the null array, as the original does
// (README.md, "Reachable states").
#[derive(Clone, Copy)]
enum SectionCount {
    Expected,
    Of(i64),
    More,
    TooMany,
}
const SECTION_COUNT_EDGES: [SectionCount; 5] =
    [SectionCount::Expected, SectionCount::Of(0), SectionCount::Of(1), SectionCount::More, SectionCount::TooMany];
fn expected(name: &str) -> i64 {
    match name {
        "difficulty" => 8,
        "espionage" => 9,
        "worker_job" => 10,
        "world_size" => 5,
        "leader" | "unit" | "map" => 3,
        "experience" | "era" => 4,
        "culture" => 6,
        "rules" | "version" => 1,
        _ => panic!("no section of {name}"),
    }
}
const TOO_MANY_JOBS: i64 = 14;
// The versions below which a section's reader fixes its records up, as far as the expected
// count's, whatever count the file had.
fn fixed_up(name: &str) -> Option<f64> {
    match name {
        "difficulty" => Some(3.06),
        "espionage" => Some(2.1),
        _ => None,
    }
}

const fn int(off: i64) -> Field {
    Field::new(off, b'i', 1)
}
const fn word(off: i64) -> Field {
    Field::new(off, b'I', 1)
}
/// The scenario object's fields that the code here uses (scenario.h).
pub const SCENARIO: Struct = Struct {
    name: "Scenario",
    size: 0x3E30,
    fields: &[
        ("major", word(0x8D8)),
        ("minor", word(0x8DC)),
        ("lowest_culture_ratio", int(0x860)),
        ("lowest_culture_ratio_index", int(0x864)),
        ("first_human_player", int(0x86C)),
        ("city_count", int(0x87C)),
        ("colony_count", int(0x884)),
        ("culture_count", int(0x888)),
        ("difficulty_count", int(0x88C)),
        ("era_count", int(0x890)),
        ("espionage_count", int(0x894)),
        ("experience_count", int(0x898)),
        ("leader_count", int(0x8A4)),
        ("start_location_count", int(0x8B0)),
        ("worker_job_count", int(0x8B8)),
        ("unit_count", int(0x8C0)),
        ("world_size_count", int(0x8C4)),
        ("cities", word(0xBAC)),
        ("colonies", word(0xBB0)),
        ("cultures", word(0xBB4)),
        ("difficulties", word(0xBB8)),
        ("eras", word(0xBBC)),
        ("espionage", word(0xBC0)),
        ("experience", word(0xBC4)),
        ("leaders", word(0x3CD4)),
        ("start_locations", word(0x3E14)),
        ("worker_jobs", word(0x3E1C)),
        ("units", word(0x3E24)),
        ("world_sizes", word(0x3E28)),
    ],
};
const _: () = SCENARIO.check();
/// A section whose array the scenario object holds: its record, its count and array fields,
/// record size, and whether the array has its count before it.
pub struct Section {
    pub name: &'static str,
    pub count: &'static str,
    pub field: &'static str,
    pub size: i64,
    pub cookie: bool,
}
const fn section_of(name: &'static str, count: &'static str, field: &'static str, size: i64, cookie: bool) -> Section {
    Section { name, count, field, size, cookie }
}
pub const SECTIONS: [Section; 12] = [
    section_of("city", "city_count", "cities", 0x48, true),
    section_of("colony", "colony_count", "colonies", 0x14, true),
    section_of("culture", "culture_count", "cultures", 0x5C, false),
    section_of("difficulty", "difficulty_count", "difficulties", 0x7C, false),
    section_of("era", "era_count", "eras", 0x10C, false),
    section_of("espionage", "espionage_count", "espionage", 0xEC, false),
    section_of("experience", "experience_count", "experience", 0x2C, false),
    section_of("leader", "leader_count", "leaders", 0x6C, true),
    section_of("start_location", "start_location_count", "start_locations", 0x10, true),
    section_of("worker_job", "worker_job_count", "worker_jobs", 0x74, false),
    section_of("unit", "unit_count", "units", 0x7C, true),
    section_of("world_size", "world_size_count", "world_sizes", 0x54, false),
];
// The sections above whose records are their file's fields, by their tags, and a CULT record's
// ratio.
fn simple_tag(name: &str) -> Option<&'static str> {
    match name {
        "culture" => Some("CULT"),
        "difficulty" => Some("DIFF"),
        "era" => Some("ERAS"),
        "espionage" => Some("ESPN"),
        "experience" => Some("EXPR"),
        "world_size" => Some("WSIZ"),
        _ => None,
    }
}
const CULTURE_RATIO: usize = 0x48;
/// The versions the edge states give the scenario: on each side of every version the readers
/// compare (major, minor), and the current; of the files the loader takes, whose major is 2 to 12
/// (scenario_load_file, 0x00594290).
pub const VERSIONS: [(i64, i64); 22] = [
    (12, 8), (2, 5), (2, 6), (2, 7), (2, 8), (2, 9), (2, 10), (3, 5), (3, 6), (3, 99), (4, 0), (11, 6), (11, 7), (11, 14),
    (11, 15), (11, 18), (11, 19), (11, 20), (12, 4), (12, 5), (12, 7), (2, 0),
];

/// The float versions of section-version: the loader passes the GAME reader major + minor * 0.01
/// of the file's VER# record (civ3/game/biq/version.h), so those of VERSIONS, which have both
/// sides of 11.19 (11.18, 11.19, 11.20) and of 12.08. The GAME reader's edge states reach each
/// with each record and cut of section-file:game. Their bits, by value.
fn float_versions() -> &'static [u32] {
    static FLOATS: OnceLock<Vec<u32>> = OnceLock::new();
    FLOATS.get_or_init(|| {
        let mut v: Vec<f32> = VERSIONS.iter().map(|(major, minor)| (*major as f64 + *minor as f64 * 0.01) as f32).collect();
        v.sort_by(f32::total_cmp);
        v.dedup();
        v.into_iter().map(f32::to_bits).collect()
    })
}

// The scenario's old_format byte and its RULE object (scenario.h), and its objects in place:
// VER#, GAME and RULE.
const OLD_FORMAT: usize = 0xBA0;
const RULES: usize = 0x3CDC;
fn in_scenario(name: &str) -> Option<i64> {
    match name {
        "version" => Some(0x8CC),
        "game" => Some(0xBC8),
        "rules" => Some(RULES as i64),
        _ => None,
    }
}
// The scenario's other sections' counts and arrays.
const OTHER_ARRAYS: [(usize, usize); 8] = [
    (0x878, 0xBA4),
    (0x880, 0xBA8),
    (0x89C, 0x3CCC),
    (0x8B4, 0x3E18),
    (0x8A0, 0x3CD0),
    (0x8AC, 0x3CC8),
    (0x8A8, 0x3CD8),
    (0x8BC, 0x3E20),
];
const LABELS: usize = 0x314; // the labels' table, as far as TFRM's reader indexes it

/// An array of a record: its pointer's and its count's offsets, and its element's size.
pub type ArrayAt = (usize, usize, i64);
const CITY_ARRAYS: [ArrayAt; 1] = [(0x20, 0x28, 4)];
const LEADER_ARRAYS: [ArrayAt; 2] = [(0x34, 0x54, 8), (0x3C, 0x50, 4)];
pub const RULES_ARRAYS: [ArrayAt; 2] = [(0x68, 0xC4, 4), (0x110, 0x118, 0x40)];
const GAME_ARRAYS: [ArrayAt; 2] = [(0x08, 0x10, 4), (0x0C, 0x10, 4)];

/// OBJECTS' entry of a record: its size and its arrays.
pub fn object(name: &str) -> (i64, &'static [ArrayAt]) {
    match name {
        "city" => (0x48, &CITY_ARRAYS),
        "leader" => (0x6C, &LEADER_ARRAYS),
        "rules" => (0x138, &RULES_ARRAYS),
        "game" => (0x3100, &GAME_ARRAYS),
        "version" => (0x2D4, &[]),
        _ => {
            let s = SECTIONS.iter().find(|s| s.name == name).unwrap_or_else(|| panic!("no object {name}"));
            (s.size, &[])
        }
    }
}

const SECTION_OBJECT_EDGES: usize = 6;
const SECTION_FILE_EDGES: i64 = 64;

/// A field's value: mostly small, and 0, -1, 6 (a difficulty that a LEAD record turns into its
/// default) or any now and then.
fn dword(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.5 {
        rng.randrange_to(8)
    } else if r < 0.8 {
        rng.choice(&[0, M32, 6, 1])
    } else {
        rng.getrandbits(32)
    }
}

fn place_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &[u8]) -> Result<i64, GenError> {
    let a = lay.place(rng, data.len() as i64, 0)?;
    st.write(a, data);
    Ok(a)
}

/// n elements (a count before them for new[] of objects) that the driver fills; or 0 for none.
pub fn array(rng: &mut Random, lay: &mut Layout, st: &mut State, n: i64, size: i64, cookie: bool) -> Result<i64, GenError> {
    if cookie {
        let a = lay.place(rng, 4 + n * size, 0)?;
        st.write_le(a, n, 4);
        return Ok(a + 4);
    }
    lay.place(rng, (n * size).max(4), 0)
}

/// n elements of random bytes, for those a writer writes or a search reads.
pub fn random_array(rng: &mut Random, lay: &mut Layout, st: &mut State, n: i64, size: i64) -> Result<i64, GenError> {
    let a = lay.place(rng, (n * size).max(4), 0)?;
    if n != 0 {
        let data = rng.randbytes((n * size) as usize);
        st.write(a, &data);
    }
    Ok(a)
}

fn simple_size(tag: &str) -> i64 {
    real_biq::simple_size(tag).unwrap_or_else(|| panic!("{tag} is no simple section")) as i64
}

/// A record of a section whose memory is its file's fields, as its reader leaves it: a real
/// scenario's, where the install has them; else of random bytes, as before. The edge states are a
/// scenario's first records of the section.
fn biq_record(rng: &mut Random, lay: &mut Layout, st: &mut State, tag: &str, edge: Option<usize>) -> Result<i64, GenError> {
    let size = simple_size(tag);
    let real = real_biq::file_records(tag);
    let a = lay.place(rng, size, 0)?;
    if !real.is_empty() {
        let body = match edge {
            Some(e) => &real[e % real.len()],
            None => rng.choice_ref(real),
        };
        st.write(a, &real_biq::memory(tag, body));
    }
    Ok(a)
}

/// The array of a section whose memory is its file's fields: conquests.biq's records (the first
/// of the install's files), as its reader leaves them, or random bytes of five records where the
/// install has none.
fn biq_records(rng: &mut Random, lay: &mut Layout, st: &mut State, tag: &str) -> Result<i64, GenError> {
    let size = simple_size(tag);
    let real = real_biq::first_file_records(tag);
    let a = lay.place(rng, size * (real.len() as i64).max(5), 0)?;
    for (i, body) in real.iter().enumerate() {
        st.write(a + size * i as i64, &real_biq::memory(tag, body));
    }
    Ok(a)
}

/// A record of `tag` as its constructor's reset leaves it (civ3/game/biq/map_objects.cpp), which
/// its section's reader reads into; the names (UNIT's 32 bytes at 0 and 57 at 0x3c) empty.
fn reset_record(rng: &mut Random, lay: &mut Layout, st: &mut State, tag: &str) -> Result<i64, GenError> {
    let (size, fields): (usize, &[(usize, &[i64])]) = match tag {
        "UNIT" => (0x7C, &[(0x20, &[1, 1, 75, 0, -1, -1, -1]), (0x78, &[0])]),
        "CLNY" => (0x14, &[(0x00, &[2, 0, -1, -1, 0])]),
        "SLOC" => (0x10, &[(0x00, &[0, 0, -1, -1])]),
        _ => panic!("no reset of {tag}"),
    };
    let mut data = Sparse::new(size);
    if tag == "UNIT" {
        data.put(0x00, &[0; 32]);
        data.put(0x3C, &[0; 57]);
    }
    for (at, values) in fields {
        for (k, v) in values.iter().enumerate() {
            data.put_u32(at + 4 * k, *v);
        }
    }
    let a = lay.place(rng, size as i64, 0)?;
    st.write_sparse(a, &data);
    Ok(a)
}

/// A record of `name` (`object`) of random bytes, its arrays allocated with their counts, or none
/// for a count of 0.
fn record_object(rng: &mut Random, lay: &mut Layout, st: &mut State, name: &str, edge: Option<usize>) -> Result<i64, GenError> {
    let (size, arrays) = object(name);
    let obj = lay.place(rng, size, 0)?;
    let data = record_object_bytes(rng, lay, st, name, edge)?;
    st.write_sparse(obj, &data);
    for (ptr, cnt, _) in arrays {
        if data.get_u32(*ptr) == 0 && data.get_u32(*cnt) == 0 {
            st.mark_reached(
                Where::Address(obj + *ptr as i64),
                Placed("array-of-none"),
                4,
            );
        }
    }
    Ok(obj)
}

/// The bytes of record_object()'s record that it sets, its arrays placed.
pub fn record_object_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, name: &str, edge: Option<usize>) -> Result<Sparse, GenError> {
    let (size, arrays) = object(name);
    let size_ = size as usize;
    let mut data = Sparse::new(size_);
    // A real scenario's record as its reader leaves it (real_biq), where the install has one;
    // its arrays below.
    let tag = tag_of(name);
    if !real_biq::file_records(tag).is_empty() {
        if real_biq::simple_size(tag).is_some() {
            data.put(0, &real_biq::memory(tag, rng.choice_ref(real_biq::file_records(tag))));
        } else if tag == "RULE" {
            // Its vtable is the constructor's, which the tests leave.
            if let Some(r) = real_record(rng, tag, real_biq::rules) {
                data.put(4, &r.0[4..]);
            }
        } else if tag == "LEAD" {
            // Its own arrays, as its reader allocates them (but in the edge states, below, the
            // record's other fields its own all the same).
            if let Some(r) = real_record(rng, tag, real_biq::leader) {
                data.put(0, &r.0);
                if edge.is_none() {
                    let units = if r.1.is_empty() { 0 } else { place_bytes(rng, lay, st, &r.1)? };
                    data.put_u32(0x34, units);
                    let techs = if r.2.is_empty() { 0 } else { place_bytes(rng, lay, st, &r.2)? };
                    data.put_u32(0x3C, techs);
                    return Ok(data);
                }
            }
        } else if matches!(tag, "GAME" | "CITY" | "UNIT" | "CLNY" | "SLOC") {
            // A record of real_biq's MAPPED as its reader leaves a real one, its arrays below: in
            // the edge states their own counts, else the record's.
            if let Some(g) = real_record(rng, tag, |body| real_biq::mapped(tag, body)) {
                data.put(0, &g.0);
                if edge.is_none() || arrays.is_empty() {
                    for ((ptr, _, _), ints) in arrays.iter().zip(&g.1) {
                        let bytes: Vec<u8> = ints.iter().flat_map(|v| (*v as i32).to_le_bytes()).collect();
                        let at = if ints.is_empty() { 0 } else { place_bytes(rng, lay, st, &bytes)? };
                        data.put_u32(*ptr, at);
                    }
                    return Ok(data);
                }
            }
        }
    }
    // A count by its offset: GAME's two arrays share a count. Drawing it twice can leave the
    // first allocation shorter than the count the writer copies.
    let mut counts: Vec<(usize, i64)> = Vec::new();
    for (ptr, cnt, elem) in arrays {
        // As many as the count, as the readers allocate them, or none for a count of 0, where the
        // readers allocate none (leader.cpp's counted; a count without its array is a failed
        // allocation's, which the reader then writes through: the game would crash).
        let n = match counts.iter().find(|c| c.0 == *cnt) {
            Some(c) => c.1,
            None => {
                let e = match edge {
                    Some(e) => e,
                    None => rng.choices_weighted(&[0usize, 1, 2, 3, 4, 5], &[3.0, 3.0, 3.0, 3.0, 1.0, 6.0], 1)[0],
                };
                let n = if e == 5 { rng.randrange(1, 4) } else { [0, 1, 3, 2, 4][e] };
                counts.push((*cnt, n));
                n
            }
        };
        let a = if n != 0 { random_array(rng, lay, st, n, *elem)? } else { 0 };
        data.put_u32(*ptr, a);
        data.put_u32(*cnt, n);
    }
    Ok(data)
}

/// The cultures' lowest ratio of conquests.biq's.
fn lowest_culture_ratio() -> i64 {
    static LOWEST: OnceLock<i64> = OnceLock::new();
    *LOWEST.get_or_init(|| {
        real_biq::first_file_records("CULT")
            .iter()
            .map(|r| {
                let m = real_biq::memory("CULT", r);
                i32::from_le_bytes([m[CULTURE_RATIO], m[CULTURE_RATIO + 1], m[CULTURE_RATIO + 2], m[CULTURE_RATIO + 3]]) as i64
            })
            .min()
            .expect("a state has cultures only where the install has them")
    })
}

/// The scenario object: its sections' arrays from none to a few records, and the version of
/// VERSIONS[edge], which it returns as the readers compare it, with the object.
pub fn scenario_object(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<(i64, f64), GenError> {
    let s = SCENARIO;
    // First, while the region has room for it in one piece.
    let obj = lay.place(rng, s.size, 0)?;
    let mut data = Sparse::new(s.size as usize);
    let (major, minor) = match edge {
        Some(e) => VERSIONS[e],
        None if rng.random() < 0.8 => rng.choice(&VERSIONS),
        None => {
            let major = rng.randrange(2, 13);
            (major, rng.randrange_to(100))
        }
    };
    // Its VER# object a real scenario's (its title and description, which a save writes), of the
    // version chosen.
    if let Some(ver) = real_biq::records(rng, "VER#", 1) {
        data.put(in_scenario("version").unwrap() as usize, &ver[0]);
    }
    s.set(&mut data, "major", major);
    s.set(&mut data, "minor", minor);
    let mut cultures = 0;
    for section in &SECTIONS {
        let (name, size) = (section.name, section.size);
        let r = rng.random();
        let mut n = if r < 0.2 { 0 } else { rng.randrange(1, 4) };
        let mut a = if r < 0.1 || name == "worker_job" { 0 } else { array(rng, lay, st, n, size, section.cookie)? };
        if name == "worker_job" {
            // TFRM's array is never smaller than the 13 jobs the reset makes and its reader
            // resizes to at the least, its count 13 (scenario_read_worker_jobs, 0x00596990); a
            // file of more than 13 it reads into that array, with room for the too many's.
            n = 13;
            a = array(rng, lay, st, TOO_MANY_JOBS, size, section.cookie)?;
        }
        // No count without its array: the resize allocates the array for its count unchecked, so
        // only a failed allocation leaves one, on which the game crashes first.
        s.set(&mut data, section.count, n);
        s.set(&mut data, section.field, a);
        // Records of a section whose memory is its file's fields: conquests.biq's, as a reading
        // before left them (the culture's lowest ratio searches them, the games' 0 or 33).
        let mut recs = 0;
        if let Some(tag) = simple_tag(name) {
            let pool = real_biq::first_file_records(tag);
            if a != 0 && n != 0 && !pool.is_empty() {
                let mut all = Vec::with_capacity((n * size) as usize);
                for _ in 0..n {
                    all.extend(real_biq::memory(tag, rng.choice_ref(pool)));
                }
                st.write(a, &all);
                recs = n;
            }
        }
        if name == "culture" {
            cultures = recs;
        }
        // A record's own arrays (a city's buildings, a leader's start units and techs), which the
        // reader's destructors of the old records free: none, or those that a reading allocated,
        // with their counts.
        if a != 0 {
            for i in 0..n {
                for (ptr, cnt, elem) in object(name).1 {
                    let k = rng.randrange_to(4);
                    let at = a + size * i;
                    let v = if k != 0 || rng.random() < 0.5 { array(rng, lay, st, k, *elem, false)? } else { 0 };
                    st.write_le(at + *ptr as i64, v, 4);
                    st.write_le(at + *cnt as i64, k, 4);
                }
            }
        }
    }
    // The lowest ratio of the cultures and its record, as the reading of the whole section left
    // them (conquests.biq's lowest, the games' 33), its record one of those here; or none (-1), as
    // the reset leaves it, now and then.
    if cultures != 0 && rng.random() < 0.7 {
        s.set(&mut data, "lowest_culture_ratio_index", rng.randrange_to(cultures));
        s.set(&mut data, "lowest_culture_ratio", lowest_culture_ratio());
    } else {
        s.set(&mut data, "lowest_culture_ratio_index", -1);
        s.set(&mut data, "lowest_culture_ratio", 0);
    }
    // The other sections' arrays, which a load's resizes free: none, as the reset leaves them (the
    // sections above have the old arrays).
    for (count_off, array_off) in OTHER_ARRAYS {
        data.put_u32(count_off, 0);
        data.put_u32(array_off, 0);
    }
    let version = version(major, minor);
    // Whether the version is before 12.03, which the loader sets from it (scenario.h's old_format)
    // before the sections' readers.
    data.put(OLD_FORMAT, &[(version < 12.03) as u8]);
    // The RULE object a real scenario's (but its vtable, the constructor's), which a save writes;
    // its arrays, which its reader's reset frees: none (the constructor's) or those of a reading
    // before, with their counts.
    if let Some(r) = real_record(rng, "RULE", real_biq::rules) {
        data.put(RULES + 4, &r.0[4..]);
    }
    for (ptr, cnt, elem) in RULES_ARRAYS {
        let n = rng.randrange_to(4);
        let a = if n != 0 || rng.random() < 0.5 { array(rng, lay, st, n, elem, false)? } else { 0 };
        data.put_u32(RULES + ptr, a);
        data.put_u32(RULES + cnt, n);
    }
    // The GAME object's two arrays of its playable civilisations, which the resize frees: none, or
    // those of a reading, of its count.
    let game = in_scenario("game").unwrap() as usize;
    let n = rng.randrange_to(4);
    for (ptr, cnt, elem) in GAME_ARRAYS {
        let a = if n != 0 || rng.random() < 0.5 { random_array(rng, lay, st, n, elem)? } else { 0 };
        data.put_u32(game + ptr, a);
        data.put_u32(game + cnt, n);
    }
    st.write_sparse(obj, &data);
    Ok((obj, version))
}

/// n bytes of a file: random, with dwords of 0 and -1 now and then, as pointers and ids are in the
/// game (world::random_object's, but all of them, as the file has them).
fn file_object(rng: &mut Random, n: usize) -> Vec<u8> {
    let mut data = rng.randbytes(n);
    for o in (0..n.saturating_sub(3)).step_by(4) {
        let r = rng.random();
        if r < 0.2 {
            data[o..o + 4].fill(if r < 0.1 { 0 } else { 0xFF });
        }
    }
    data
}

fn count_of(counts: &[(char, i64)], key: char) -> i64 {
    counts.iter().find(|c| c.0 == key).unwrap_or_else(|| panic!("no count {key}")).1
}

/// The count keys of a format, in its order, each once.
pub fn format_keys(fmt: &[Item]) -> Vec<char> {
    let mut keys = Vec::new();
    for item in fmt {
        if let Count(k) = item {
            if !keys.contains(k) {
                keys.push(*k);
            }
        }
    }
    keys
}

/// The fields of a record of the format, as the file has them, each array of its count's elements
/// (a negative one or more than 0x100 has none in the file: the reader cannot allocate it).
pub fn record_bytes(rng: &mut Random, fmt: &[Item], counts: &[(char, i64)]) -> Vec<Vec<u8>> {
    fmt.iter()
        .map(|item| match *item {
            Bytes(n) => file_object(rng, n),
            Dword => (dword(rng) as u32).to_le_bytes().to_vec(),
            Count(key) => (count_of(counts, key) as u32).to_le_bytes().to_vec(),
            Array(key, size) => {
                let n = count_of(counts, key);
                if 0 < n && n <= 0x100 {
                    rng.randbytes(size * n as usize)
                } else {
                    Vec::new()
                }
            }
        })
        .collect()
}

/// A record of `name`'s format with its length before it and bytes after it, and how many of them
/// the file has: in the edge states each length of LENGTH_EDGES, then a cut at each field, with
/// each count of COUNT_EDGES (with `small`, as a section's records have them, a few).
fn record_file(rng: &mut Random, name: &str, edge: Option<usize>, small: bool) -> (Vec<u8>, usize) {
    let fmt = format(name);
    // In the format's order, so that every run gives each count the same random number.
    let keys = format_keys(fmt);
    let mut counts: Vec<(char, i64)>;
    if small {
        counts = keys.iter().map(|k| (*k, rng.randrange_to(4))).collect();
    } else {
        let edges: &[i64] = if name == "rules" { &CLAMPED_COUNT_EDGES } else { &COUNT_EDGES };
        if let Some(e) = edge {
            let mut sorted = keys.clone();
            sorted.sort_unstable();
            counts = sorted.into_iter().enumerate().map(|(i, k)| (k, edges[(e / 2 + i) % edges.len()])).collect();
        } else {
            counts = keys.iter().map(|k| (*k, if rng.random() < 0.2 { rng.choice(edges) } else { rng.randrange_to(4) })).collect();
        }
    }
    // The RULE reader allocates at most 100 parts, so 101 has 100 in it.
    if name == "rules" {
        for c in &mut counts {
            if c.0 == 'p' && c.1 == 101 {
                c.1 = 100;
            }
        }
    }
    let fields = record_bytes(rng, fmt, &counts);
    let full = fields.concat();
    let cases = LENGTH_EDGES.len() + fmt.len();
    let e = match edge {
        Some(e) => e % cases,
        None if rng.random() < 0.5 => rng.randrange_to(cases as i64) as usize,
        None => 0,
    };
    let (length, have);
    if e < LENGTH_EDGES.len() {
        let v = LENGTH_EDGES[e];
        length = match v {
            LengthEdge::Full | LengthEdge::Eof => full.len(),
            LengthEdge::Empty => 0,
            LengthEdge::Odd => 3,
            LengthEdge::Longer(n) => full.len() + n,
        };
        let mut held = match v {
            LengthEdge::Eof => rng.randrange_to(full.len() as i64 + 1) as usize,
            // Of the longer lengths only 0x10's has the bytes past the fields.
            LengthEdge::Longer(n) if n > 3 => full.len() + n,
            _ => full.len(),
        };
        // Not inside a count: a read of part of it keeps the bytes of the count before it above
        // those it read, a count that no file has.
        let mut at = 0;
        for (item, field) in fmt.iter().zip(&fields) {
            if matches!(item, Count(_)) && at < held && held < at + field.len() {
                held = at;
            }
            at += field.len();
        }
        // Nor before WMAP's count, its first field: the count's bytes the file lacks are then those
        // of the local's push of ecx, the map's address (0x005f41b0), and the reader allocates and
        // clears 4 bytes for each (0x005f4221 to 0x005f4246), some 41 MB for the game's map at
        // 0x009c736c, which the tester's heap cannot hold ("Reachable states"; world_map_read,
        // civ3/game/biq/map_records.cpp).
        if name == "world_map" && held < 4 {
            held = 4.min(full.len());
        }
        have = held;
    } else {
        // The length cut at a field: what is left is short of it. A reader skips a field of bytes
        // that the rest of the length cannot hold and reads the next fields from its bytes, so
        // that a cut inside one before a count reads the count from the file's other bytes, which
        // it then allocates for unchecked: old files' records are shorter at a field, and the cuts
        // inside one are of those with no count after.
        let k = (e - LENGTH_EDGES.len()) % fmt.len();
        let mut inside = if fields[k].is_empty() { 0 } else { rng.randrange_to(fields[k].len() as i64) as usize };
        if fmt[k + 1..].iter().any(|item| matches!(item, Count(_))) {
            inside = 0;
        }
        length = fields[..k].iter().map(Vec::len).sum::<usize>() + inside;
        have = full.len();
    }
    // All of the record and the bytes after it, of which the file has `have`: a section's record
    // before its last has all its fields, where the file goes on after it.
    let mut out = (length as u32).to_le_bytes().to_vec();
    out.extend(full);
    out.extend(rng.randbytes(0x20));
    let held = 4 + have.min(out.len() - 4);
    (out, held)
}

/// The scenario's version as the readers compare it: the minor unsigned, the major signed.
fn version(major: i64, minor: i64) -> f64 {
    minor as f64 * 0.01 + (if major & 1 << 31 != 0 { major - (1 << 32) } else { major }) as f64
}

/// A section: its tag, a count of SECTION_COUNT_EDGES and as many records. Each but the last ends
/// where its length says, so that the next one starts there: a record cut short or extended is one
/// of a shorter or longer length, rather than bytes that its next would start inside. A file older
/// than its reader's fix-ups (`scenario`, the version, below fixed_up) has the expected count,
/// which those versions' editors wrote: the fix-ups set fields of each record the game expects,
/// through the array of as many as the file has.
fn section_file(rng: &mut Random, name: &str, edge: Option<usize>, scenario: Option<f64>) -> Vec<u8> {
    let cases = SECTION_COUNT_EDGES.len();
    let mut e = match edge {
        Some(e) => e % cases,
        None if rng.random() < 0.6 => 0,
        None => rng.randrange_to(cases as i64) as usize,
    };
    // A version at a fix-up's bound, in single precision, can be either side.
    if let (Some(v), Some(bound)) = (scenario, fixed_up(name)) {
        if v < bound + 0.01 {
            e = 0;
        }
    }
    let expected = expected(name);
    let n = match SECTION_COUNT_EDGES[e] {
        SectionCount::Expected => expected,
        SectionCount::More => expected + 1,
        SectionCount::TooMany => {
            if name == "worker_job" {
                TOO_MANY_JOBS
            } else {
                expected + 2
            }
        }
        SectionCount::Of(v) => v,
    };
    let mut out = tag_of(name).as_bytes().to_vec();
    out.extend((n as u32).to_le_bytes());
    let count = n.min(16) as usize;
    let mut whole = true;
    for i in 0..count {
        let case = if rng.random() < 0.8 { None } else { Some(edge.unwrap_or(0) + i) };
        let (rec, have) = record_file(rng, name, case, true);
        let end = 4 + u32::from_le_bytes([rec[0], rec[1], rec[2], rec[3]]) as usize;
        if i == count - 1 {
            out.extend_from_slice(&rec[..have]);
        } else {
            let start = out.len();
            out.extend_from_slice(&rec);
            out.extend(rng.randbytes(end.saturating_sub(rec.len())));
            out.truncate(start + end);
        }
        whole = have >= end;
    }
    // Bytes after the section, but not after a file that ends inside its last record, whose reads
    // past it would take its counts from them.
    let tail = rng.randbytes(8);
    if whole {
        out.extend(tail);
    }
    out
}

/// The labels' table: pointers to a few strings, one of them longer than the names' 31 bytes.
fn labels(rng: &mut Random, lay: &mut Layout, st: &mut State) -> Result<i64, GenError> {
    let mut strings = [0; 3];
    for (slot, n) in strings.iter_mut().zip([5usize, 12, 0x30]) {
        let s = lay.place(rng, n as i64 + 1, 0)?;
        let mut text: Vec<u8> = (0..n).map(|_| rng.choice(b"abcXYZ ")).collect();
        text.push(0);
        st.write(s, &text);
        *slot = s;
    }
    let table = lay.place(rng, 4 * LABELS as i64, 0)?;
    let all: Vec<u8> = (0..LABELS).flat_map(|_| (rng.choice(&strings) as u32).to_le_bytes()).collect();
    st.write(table, &all);
    Ok(table)
}

// The state's scenario's version, which tells a section's file.
struct ScenarioVersion(f64);
/// The section-scenario's object and a record-tag's tag, for record-index.
struct ScenarioAt(i64);
struct RecordTag(i64);
// The tags that the scenario's record look-up is asked for: GOOD and TERR, the only ones its one
// caller, the map's slot 0x8c (0x005d90d0), is given (map_placement.cpp, map_queries.cpp,
// map_slots.cpp, map_rivers.cpp; the original's pushes at 0x004e54c3, 0x005e9a22 and so on); the
// other sections' FOURCCs in the code are their writers' (0x00597147 to 0x00597dc4). And where
// the scenario object keeps their counts (ScenarioLayout's resource_count and terrain_count).
const RECORD_TAGS: [(i64, i64); 2] = [(0x444F4F47, 0x89C), (0x52524554, 0x8BC)];
// Their arrays' fields (resources, terrains), their records' sizes, and their counts as real
// scenarios have them (GOOD's 17 to 26, TERR's 14).
const RECORD_ARRAYS: [(i64, i64, &[i64]); 2] = [(0x3CCC, 0x5C, &[17, 26]), (0x3E20, 0xF0, &[14])];

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let param = k.text.split_once(':').map_or("", |p| p.1);
    // The readers and the resize functions allocate their arrays unchecked: the game would crash
    // where an allocation failed.
    if matches!(k.base, "section-file" | "section-scenario") {
        cx.ctx.allocations_hold = true;
    }
    let a = match k.base {
        "biq-record" => biq_record(cx.rng, cx.lay, cx.st, param, edge)?,
        "biq-records" => {
            let a = biq_records(cx.rng, cx.lay, cx.st, param)?;
            // The scenario's count of them, as its load sets it with its records, where no world set one
            // (or where an earlier argument's world set both the array and its count, and these records
            // replace the array): what reads the scenario's records by its count (the Civilopedia's tables,
            // gen-ui's civilopedia) finds these.
            let (array, count) = match param {
                "BLDG" => (Some("scenario_buildings"), Some("scenario_building_count")),
                "TECH" => (Some("scenario_techs"), Some("scenario_tech_count")),
                "GOOD" => (Some("scenario_goods"), Some("scenario_good_count")),
                "ERAS" => (Some("scenario_eras"), Some("scenario_era_count")),
                _ => (None, None),
            };
            let replaced = array.and_then(|name| cx.places.get(name)).is_some_and(|at| cx.st.contains_write(*at));
            if let Some(&at) = count.and_then(|name| cx.places.get(name))
                && (!cx.st.contains_write(at) || replaced)
            {
                cx.st.write32(at, real_biq::first_file_records(param).len() as i64);
            }
            a
        }
        "biq-reset" => reset_record(cx.rng, cx.lay, cx.st, param)?,
        "section-object" => match in_scenario(param) {
            // The scenario's own objects are where the game has them, in a scenario (as its loader
            // passes them).
            Some(at) => {
                let (obj, version) = scenario_object(cx.rng, cx.lay, cx.st, None)?;
                cx.ctx.set(ScenarioVersion(version));
                let data = record_object_bytes(cx.rng, cx.lay, cx.st, param, edge)?;
                cx.st.write_sparse(obj + at, &data);
                obj + at
            }
            None => {
                // The copy's arrays are allocated anew of the other's counts, as the game's heap gives them.
                if cx.ctx.function == "biq_leader_assign" {
                    cx.ctx.allocations_hold = true;
                }
                let obj = record_object(cx.rng, cx.lay, cx.st, param, edge)?;
                // A start unit is set in an array of them its caller has just allocated (biq_leader_assign):
                // one at least.
                if cx.ctx.function == "biq_leader_set_start_unit" && cx.st.read_word32(obj + 0x54).unwrap_or(0) as i32 <= 0 {
                    let units = cx.lay.place(cx.rng, 8, 0)?;
                    cx.st.write(units, &[1, 0, 0, 0, 0xff, 0xff, 0xff, 0xff]);
                    cx.st.write32(obj + 0x34, units);
                    cx.st.write32(obj + 0x54, 1);
                }
                obj
            }
        },
        "section-scenario" => {
            let (obj, version) = scenario_object(cx.rng, cx.lay, cx.st, edge)?;
            cx.ctx.set(ScenarioVersion(version));
            cx.ctx.set(ScenarioAt(obj));
            obj
        }
        "record-tag" => {
            let tag = match edge {
                Some(e) => RECORD_TAGS[e].0,
                None => cx.rng.choice(&RECORD_TAGS.map(|t| t.0)),
            };
            cx.ctx.set(RecordTag(tag));
            // The section's records where the scenario has none of them (SECTIONS has no GOOD or
            // TERR, and a real scenario has records of both): an array of a real scenario's count,
            // which the look-up only addresses.
            let obj = cx.ctx.get::<ScenarioAt>().unwrap_or_else(|| panic!("a record-tag needs a section-scenario")).0;
            let k = RECORD_TAGS.iter().position(|t| t.0 == tag).unwrap();
            let (array_at, size, counts) = RECORD_ARRAYS[k];
            if cx.st.read_word32(obj + RECORD_TAGS[k].1).unwrap_or(0) <= 0 {
                let n = cx.rng.choice(counts);
                let array = cx.lay.place(cx.rng, n * size, 0)?;
                cx.st.write32(obj + RECORD_TAGS[k].1, n);
                cx.st.write32(obj + array_at, array);
            }
            tag
        }
        "record-index" => {
            // An index its callers ask for: -1 for the section's count, or a record's, below the count
            // (a tile's resource or terrain, a loop's index over the count).
            let obj = cx.ctx.get::<ScenarioAt>().unwrap_or_else(|| panic!("a record-index needs a section-scenario")).0;
            let tag = cx.ctx.get::<RecordTag>().unwrap_or_else(|| panic!("a record-index needs a record-tag before it")).0;
            let at = RECORD_TAGS.iter().find(|t| t.0 == tag).unwrap().1;
            let count = cx.st.read_word32(obj + at).unwrap_or(0);
            if count <= 0 || edge == Some(0) || edge.is_none() && cx.rng.random() < 0.3 {
                M32
            } else {
                match edge {
                    Some(_) => count - 1,
                    None => cx.rng.randrange_to(count),
                }
            }
        }
        "section-version" => {
            let floats = float_versions();
            i64::from(match edge {
                Some(e) => floats[e],
                None => cx.rng.choice(floats),
            })
        }
        "section-file" => {
            let (name, section) = param.split_once(':').unwrap_or((param, ""));
            let data = if section.is_empty() {
                let (mut rec, have) = record_file(cx.rng, name, edge, false);
                rec.truncate(have);
                rec
            } else {
                section_file(cx.rng, name, edge, cx.ctx.get::<ScenarioVersion>().map(|v| v.0))
            };
            let w = cx.world.as_deref().expect("a stream's kind has the stdio world");
            files::read_stream(cx.rng, cx.lay, cx.st, w, &data, None)?
        }
        _ => labels(cx.rng, cx.lay, cx.st)?,
    };
    Ok(Val::Int(a))
}

pub fn module() -> Module {
    Module {
        name: "sections",
        kinds: vec![
            KindDecl::new("biq-record", 4).param(),
            KindDecl::new("biq-records", 1).param(),
            KindDecl::new("biq-reset", 1).param(),
            KindDecl::new("section-object", SECTION_OBJECT_EDGES as i64).param().wide(),
            KindDecl::new("section-scenario", VERSIONS.len() as i64).param(),
            KindDecl::new("record-tag", RECORD_TAGS.len() as i64),
            KindDecl::new("record-index", 2),
            KindDecl::new("section-file", SECTION_FILE_EDGES).param().files(),
            KindDecl::new("section-version", float_versions().len() as i64).param(),
            KindDecl::new("section-labels", 1).param(),
        ],
        // The scenario first: its version says which counts its files have.
        looping: Some(Loop::First(&["section-scenario"])),
        value: Some(value),
        ..Module::default()
    }
}
