//! The records of the real scenarios: the install's conquests.biq and its
//! scenarios' BIQ files, read at test time (as the corpus of the dcl, text,
//! flc and pcx tests is), never kept in the checkout. The generators take them
//! as the base of the records they make (the tester's README, "Reachable
//! states"): a record of a real scenario is one the game reads, and an edge
//! case varies it within what the game's readers or the editor give
//! (data/limits.toml).
//!
//! The file: each section is its tag, a count and as many records, each its
//! length and its fields as the file has them; in memory a record of most
//! sections holds the fields as in the file after a dword of the bytes its
//! reader left unread (0 for a whole record). FLAV's records are nested and
//! have no length, so the reading skips to the next section's tag after it.
//!
//! `load(game_dir)` reads them once for the process; the generators then use
//! `records`, `memory` and `file_records`, which give nothing where the
//! install has no BIQ files (the generators keep their own records then).

use std::collections::HashMap;
use std::path::Path;
use std::sync::{OnceLock, RwLock};

use civ3_gen::harness::GenError;
use civ3_gen::pyrandom::Random;

/// Every section's tag, for the skip after FLAV.
pub const TAGS: [&[u8; 4]; 28] = [
    b"VER#", b"BLDG", b"CTZN", b"CULT", b"DIFF", b"ERAS", b"ESPN", b"EXPR", b"GOOD", b"GOVT", b"RULE", b"PRTO", b"RACE",
    b"TECH", b"TFRM", b"TERR", b"WSIZ", b"FLAV", b"WCHR", b"WMAP", b"TILE", b"CONT", b"SLOC", b"CITY", b"UNIT", b"CLNY",
    b"GAME", b"LEAD",
];
const FLAV: &[u8; 4] = b"FLAV";

/// The sections whose records in memory are the file's fields after the
/// unread dword, by their record's size.
pub fn simple_size(tag: &str) -> Option<usize> {
    Some(match tag {
        "BLDG" => 0x110,
        "CTZN" => 0x80,
        "CULT" => 0x5C,
        "DIFF" => 0x7C,
        "ERAS" => 0x10C,
        "ESPN" => 0xEC,
        "EXPR" => 0x2C,
        "GOOD" => 0x5C,
        "TECH" => 0x74,
        "TFRM" => 0x74,
        "WSIZ" => 0x54,
        "VER#" => 0x2D4,
        _ => return None,
    })
}

fn i32_at(data: &[u8], at: usize) -> Option<i64> {
    let b = data.get(at..at.checked_add(4)?)?;
    Some(i32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64)
}

fn u32_at(data: &[u8], at: usize) -> Option<i64> {
    let b = data.get(at..at.checked_add(4)?)?;
    Some(u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64)
}

fn put_i32(m: &mut [u8], at: usize, v: i64) {
    m[at..at + 4].copy_from_slice(&(v as i32).to_le_bytes());
}

fn tag_index(tag: &str) -> Option<usize> {
    TAGS.iter().position(|t| t.as_slice() == tag.as_bytes())
}

/// `data.find(tag, from)`.
fn find(data: &[u8], tag: &[u8; 4], from: usize) -> Option<usize> {
    let hay = data.get(from..)?;
    hay.windows(4).position(|w| w == tag).map(|k| k + from)
}

/// A BIQ file's records by section (TAGS' order, None for one it has not):
/// each record's fields, without its length, as far as the sections that
/// have lengths go.
pub fn parse(data: &[u8]) -> Vec<Option<Vec<Vec<u8>>>> {
    let mut out: Vec<Option<Vec<Vec<u8>>>> = vec![None; TAGS.len()];
    let mut o = if matches!(data.get(..4), Some(b"BICX" | b"BIC " | b"BICQ")) { 4 } else { 0 };
    while o + 8 <= data.len() {
        let tag = &data[o..o + 4];
        let Some(index) = TAGS.iter().position(|t| t.as_slice() == tag) else { break };
        let n = i32_at(data, o + 4).expect("eight bytes were checked");
        o += 8;
        if TAGS[index] == FLAV {
            // `x > 0`: an offset of 0 is no next section, as Python's filter has it.
            let next = TAGS.iter().filter(|t| **t != FLAV).filter_map(|t| find(data, t, o)).filter(|x| *x > 0).min();
            let Some(next) = next else { break };
            o = next;
            continue;
        }
        let recs = out[index].get_or_insert_with(Vec::new);
        for _ in 0..n.max(0) {
            if o + 4 > data.len() {
                return out;
            }
            let length = i32_at(data, o).expect("four bytes were checked");
            if length < 0 || o as i64 + 4 + length > data.len() as i64 {
                return out;
            }
            recs.push(data[o + 4..o + 4 + length as usize].to_vec());
            o += 4 + length as usize;
        }
    }
    out
}

// PKWARE DCL's codes, as zlib's blast.c writes them: run lengths of code
// lengths, each byte (count - 1) << 4 | length, for the lengths' 16 groups and
// the distances' 64 high bits; and the groups' base lengths and extra bits.
const LENGTH_CODES: [u8; 6] = [2, 35, 36, 53, 38, 23];
const DISTANCE_CODES: [u8; 7] = [2, 20, 53, 230, 247, 151, 248];
const LENGTH_BASE: [usize; 16] = [3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264];
const LENGTH_EXTRA: [u32; 16] = [0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8];

/// The counts of codes by length and the symbols in code order.
fn huffman(runs: &[u8]) -> ([usize; 14], Vec<usize>) {
    let lengths: Vec<usize> =
        runs.iter().flat_map(|b| std::iter::repeat_n((b & 15) as usize, (b >> 4) as usize + 1)).collect();
    let mut count = [0; 14];
    for n in &lengths {
        count[*n] += 1;
    }
    let mut symbols = Vec::with_capacity(lengths.len());
    for n in 1..14 {
        symbols.extend(lengths.iter().enumerate().filter(|(_, m)| **m == n).map(|(s, _)| s));
    }
    (count, symbols)
}

struct Bits<'a> {
    data: &'a [u8],
    pos: usize,
    buf: u32,
    n: u32,
}

impl Bits<'_> {
    fn take(&mut self, n: u32) -> Option<u32> {
        while self.n < n {
            self.buf |= (*self.data.get(self.pos)? as u32) << self.n;
            self.pos += 1;
            self.n += 8;
        }
        let v = self.buf & ((1u32 << n) - 1);
        self.buf >>= n;
        self.n -= n;
        Some(v)
    }

    fn decode(&mut self, code: &([usize; 14], Vec<usize>)) -> Option<usize> {
        let (mut v, mut first, mut index) = (0, 0, 0);
        for n in 1..14 {
            // The codes' bits are inverted.
            v |= (self.take(1)? ^ 1) as usize;
            if v < first + code.0[n] {
                return Some(code.1[index + v - first]);
            }
            index += code.0[n];
            first = (first + code.0[n]) << 1;
            v <<= 1;
        }
        None
    }
}

/// savediff.explode: a binary-mode DCL stream's bytes, or None where Python's
/// raises ValueError.
pub fn explode(data: &[u8]) -> Option<Vec<u8>> {
    if data.len() < 2 || data[0] != 0 || !(4..=6).contains(&data[1]) {
        return None;
    }
    let dict_bits = data[1] as u32;
    let mut bits = Bits { data, pos: 2, buf: 0, n: 0 };
    let (lengths, distances) = (huffman(&LENGTH_CODES), huffman(&DISTANCE_CODES));
    let mut out = Vec::new();
    loop {
        if bits.take(1)? == 0 {
            out.push(bits.take(8)? as u8);
            continue;
        }
        let group = bits.decode(&lengths)?;
        let length = LENGTH_BASE[group] + bits.take(LENGTH_EXTRA[group])? as usize;
        if length == 519 {
            return Some(out);
        }
        let low = if length == 2 { 2 } else { dict_bits };
        let dist = (bits.decode(&distances)? << low) + bits.take(low)? as usize + 1;
        if dist > out.len() {
            return None;
        }
        // An overlapping backreference repeats its initial period, which a
        // copy byte by byte does.
        let start = out.len() - dist;
        for k in 0..length {
            out.push(out[start + k]);
        }
    }
}

struct Biq {
    game_dir: String,
    // By TAGS' index.
    files: [Vec<Vec<u8>>; TAGS.len()],
    // Each file's count of records of each section it has.
    counts: [Vec<i64>; TAGS.len()],
    // The first file's (conquests.biq's) records alone.
    first: [Vec<Vec<u8>>; TAGS.len()],
    // Each file's (PRTO records, base types).
    unit_counts: Vec<(i64, i64)>,
}

static LOADED: OnceLock<Biq> = OnceLock::new();
static NOTHING: Biq = Biq {
    game_dir: String::new(),
    files: [const { Vec::new() }; TAGS.len()],
    counts: [const { Vec::new() }; TAGS.len()],
    first: [const { Vec::new() }; TAGS.len()],
    unit_counts: Vec::new(),
};

fn biq() -> &'static Biq {
    LOADED.get().unwrap_or(&NOTHING)
}

/// What `glob(dir/*.biq)` then `sorted` give: a dot file isn't matched.
fn scenario_files(dir: &Path) -> Vec<String> {
    let Ok(entries) = std::fs::read_dir(dir) else { return Vec::new() };
    let mut out: Vec<String> = entries
        .filter_map(|e| {
            let name = e.ok()?.file_name().into_string().ok()?;
            (name.ends_with(".biq") && !name.starts_with('.')).then_some(name)
        })
        .collect();
    out.sort();
    out
}

fn read_all(game_dir: &str) -> Biq {
    let mut biq = Biq {
        game_dir: game_dir.to_owned(),
        files: Default::default(),
        counts: Default::default(),
        first: Default::default(),
        unit_counts: Vec::new(),
    };
    let conquests = Path::new(game_dir).join("Conquests");
    let scenarios = conquests.join("Scenarios");
    let mut paths = vec![conquests.join("conquests.biq")];
    paths.extend(scenario_files(&scenarios).into_iter().map(|n| scenarios.join(n)));
    let mut have_first = false;
    for path in paths {
        let Ok(mut raw) = std::fs::read(path) else { continue };
        if raw.first() == Some(&0) && matches!(raw.get(1), Some(4..=6)) {
            match explode(&raw) {
                Some(exploded) => raw = exploded,
                None => continue,
            }
        }
        let parsed = parse(&raw);
        // Python's `if not _first`: the first file that has any section.
        if !have_first && parsed.iter().any(Option::is_some) {
            have_first = true;
            for (k, recs) in parsed.iter().enumerate() {
                biq.first[k] = recs.clone().unwrap_or_default();
            }
        }
        // The file's unit types and its base types among them, those whose
        // base_type (0xa0 in memory, 0x9c in the record) is -1.
        let prto = TAGS.iter().position(|t| *t == b"PRTO").expect("a tag");
        if let Some(recs) = &parsed[prto] {
            if !recs.is_empty() {
                let bases = recs.iter().filter(|r| r.len() >= 0xA0 && i32_at(r, 0x9C) == Some(-1)).count();
                biq.unit_counts.push((recs.len() as i64, bases as i64));
            }
        }
        for (k, recs) in parsed.into_iter().enumerate() {
            if let Some(recs) = recs {
                biq.counts[k].push(recs.len() as i64);
                biq.files[k].extend(recs);
            }
        }
    }
    biq
}

/// Reads the install's BIQ files once (conquests.biq first, then the
/// scenarios'), each exploded where the game compressed it. A process has one
/// install: another one is a config error.
pub fn load(game_dir: &str) {
    let biq = LOADED.get_or_init(|| read_all(game_dir));
    assert_eq!(biq.game_dir, game_dir, "real_biq was loaded from another install");
}

/// The real scenarios' records of the section, as the file has them.
pub fn file_records(tag: &str) -> &'static [Vec<u8>] {
    tag_index(tag).map_or(&[], |k| &biq().files[k])
}

/// Each real scenario file's count of PRTO records and of its base types
/// among them (base_unit_type_count).
pub fn unit_counts() -> &'static [(i64, i64)] {
    &biq().unit_counts
}

/// Each real scenario file's count of records of the section.
pub fn counts(tag: &str) -> &'static [i64] {
    tag_index(tag).map_or(&[], |k| &biq().counts[k])
}

/// The section's records of the first file read (conquests.biq), as a
/// scenario's own array of them.
pub fn first_file_records(tag: &str) -> &'static [Vec<u8>] {
    tag_index(tag).map_or(&[], |k| &biq().first[k])
}

/// A record of a SIMPLE section as its reader leaves it in memory: the
/// unread dword (0 for a whole record) and the fields.
pub fn memory(tag: &str, body: &[u8]) -> Vec<u8> {
    let size = simple_size(tag).unwrap_or_else(|| panic!("{tag} is no simple section"));
    let mut m = vec![0; size];
    let n = body.len().min(size - 4);
    m[..4].copy_from_slice(&(body.len().saturating_sub(size - 4) as u32).to_le_bytes());
    m[4..4 + n].copy_from_slice(&body[..n]);
    m
}

/// n records of a SIMPLE section in memory, each drawn from the real
/// scenarios', or None where the install has none.
pub fn records(rng: &mut Random, tag: &str, n: usize) -> Option<Vec<Vec<u8>>> {
    let recs = file_records(tag);
    if recs.is_empty() {
        return None;
    }
    Some((0..n).map(|_| memory(tag, rng.choice_ref(recs))).collect())
}

// The RULE object (biq/game_rules.h): its fields as in the file, but for the
// two counts, which the file has before their arrays and the object among its
// dwords (spaceship_part_count at 0xc4, culture_level_count at 0x118); the
// arrays are new[]'s, which the object points to.
pub const RULES_SIZE: usize = 0x138;
pub const RULES_PARTS: usize = 0x68;
pub const RULES_PART_COUNT: usize = 0xC4;
pub const RULES_NAMES: usize = 0x110;
pub const RULES_NAME_COUNT: usize = 0x118;

fn ints_at(body: &[u8], at: usize, n: usize) -> Option<Vec<i64>> {
    let end = at.checked_add(n.checked_mul(4)?)?;
    let b = body.get(at..end)?;
    Some(b.chunks_exact(4).map(|c| i32::from_le_bytes([c[0], c[1], c[2], c[3]]) as i64).collect())
}

/// A RULE record's object (its vtable 0, its arrays' pointers 0 for the
/// caller to set), its spaceship parts and its culture levels' names, or
/// None for a record shorter than its fields.
pub fn rules(body: &[u8]) -> Option<(Vec<u8>, Vec<i64>, Vec<u8>)> {
    // A negative count is struct's error (its format is refused), or a slice
    // that isn't the count's: None either way.
    let parts_n = usize::try_from(i32_at(body, 0x60)?).ok()?;
    let mut o = 0x64;
    let parts = ints_at(body, o, parts_n)?;
    o += 4 * parts_n;
    let ints = ints_at(body, o, 33)?;
    o += 4 * 33;
    let levels_at = o;
    o += 28;
    let names_n = usize::try_from(i32_at(body, o)?).ok()?;
    o += 4;
    let names = body.get(o..o + 0x40 * names_n)?.to_vec();
    o += 0x40 * names_n;
    let tail = ints_at(body, o, 8)?;
    let mut data = vec![0; RULES_SIZE];
    data[8..0x68].copy_from_slice(&body[..0x60]);
    let mut at = 0x6C;
    for v in ints[..22].iter().chain([&(parts_n as i64)]).chain(&ints[22..]) {
        put_i32(&mut data, at, *v);
        at += 4;
    }
    data[0xF4..0xF4 + 28].copy_from_slice(&body[levels_at..levels_at + 28]);
    put_i32(&mut data, RULES_NAMES + 4, tail[0]);
    put_i32(&mut data, RULES_NAME_COUNT, names_n as i64);
    for (k, v) in tail[1..].iter().enumerate() {
        put_i32(&mut data, RULES_NAME_COUNT + 4 + 4 * k, *v);
    }
    Some((data, parts, names))
}

// A LEAD record (biq/leader.h): the file's fields, but for its two arrays,
// which the object points to (start_units 0x34, start_techs 0x3c), and their
// counts, among its dwords (0x54, 0x50).
pub const LEADER_SIZE: usize = 0x6C;

/// A LEAD record's object (its arrays' pointers 0 for the caller), its start
/// units (8 bytes each) and its start techs (4 each), or None for a record
/// shorter than its fields.
pub fn leader(body: &[u8]) -> Option<(Vec<u8>, Vec<u8>, Vec<u8>)> {
    let (custom, human) = (i32_at(body, 0)?, i32_at(body, 4)?);
    // Python's slices of a negative count never have its length: None.
    let units_n = usize::try_from(i32_at(body, 0x30)?).ok()?;
    let mut o = 0x34;
    let units = body.get(o..o + 8 * units_n)?;
    o += 8 * units_n;
    let gender = i32_at(body, o)?;
    let techs_n = usize::try_from(i32_at(body, o + 4)?).ok()?;
    o += 8;
    let techs = body.get(o..o + 4 * techs_n)?;
    o += 4 * techs_n;
    let numbers = ints_at(body, o, 8)?;
    o += 32;
    let embassies = *body.get(o)?;
    let mut data = vec![0; LEADER_SIZE];
    put_i32(&mut data, 4, custom);
    put_i32(&mut data, 8, human);
    data[0x0C..0x34].copy_from_slice(&body[8..0x30]);
    put_i32(&mut data, 0x38, gender);
    let [difficulty, era, cash, government, civ, color, skip, unknown_64] = numbers[..] else { unreachable!() };
    for (k, v) in [difficulty, era, cash, government, techs_n as i64, units_n as i64, civ, color, skip, unknown_64]
        .into_iter()
        .enumerate()
    {
        put_i32(&mut data, 0x40 + 4 * k, v);
    }
    data[0x68] = embassies;
    Some((data, units.to_vec(), techs.to_vec()))
}

// A PRTO record (biq/unit_type.h): its fields as in the file from 0x4 to its
// first list (but for padding at 0xCE), each list's first dword and count,
// then its ints; the enslaved unit between the lists, and the last fields (a
// byte, then three dwords) at 0x128.
pub const UNIT_TYPE_SIZE: usize = 0x138;
pub const UNIT_TYPE_FIELDS: usize = 0xDC;
pub const UNIT_TYPE_LISTS: [usize; 3] = [0xDC, 0xF8, 0x110];
pub const UNIT_TYPE_ENSLAVE: usize = 0xF4;

/// A PRTO record's memory as its reader leaves it, but its lists' vectors,
/// and each list's first dword; None for a record of another shape.
pub fn unit_type(body: &[u8]) -> Option<(Vec<u8>, [i64; 3])> {
    let mut m = vec![0; UNIT_TYPE_SIZE];
    // The fields but the two bytes of padding after ignore_movement_cost.
    let mut at = UNIT_TYPE_FIELDS - 6;
    if body.len() < at {
        return None;
    }
    m[4..0xCE].copy_from_slice(&body[..0xCA]);
    m[0xD0..UNIT_TYPE_FIELDS].copy_from_slice(&body[0xCA..at]);
    // The reader's cost in tens for a record of an older cost format.
    let (cost, fmt) = (i32_at(&m, 0x54)?, i32_at(&m, 0xD4)?);
    if fmt < 7 {
        // Wraps as (cost * 10 + 2^31) % 2^32 - 2^31 does.
        put_i32(&mut m, 0x54, cost * 10);
    }
    put_i32(&mut m, 0xD4, 7);
    let mut firsts = [0; 3];
    for (i, first) in firsts.iter_mut().enumerate() {
        if body.len() < at + 8 {
            return None;
        }
        let (u0, n) = (i32_at(body, at)?, u32_at(body, at + 4)? as usize);
        at += 8 + 4 * n;
        *first = u0;
        if i == 0 {
            if body.len() < at + 4 {
                return None;
            }
            m[UNIT_TYPE_ENSLAVE..UNIT_TYPE_ENSLAVE + 4].copy_from_slice(&body[at..at + 4]);
            at += 4;
        }
    }
    if body.len() < at + 13 {
        return None;
    }
    m[0x128] = body[at];
    m[0x12C..0x138].copy_from_slice(&body[at + 1..at + 13]);
    Some((m, firsts))
}

#[derive(Clone, Copy)]
enum Mapped {
    /// The count of the record's arrays' ints, and where the object has it.
    Count(usize),
    /// An array of them, which the object points to at the offset.
    Array,
    Span(usize, usize),
}
use Mapped::{Array, Count, Span};

// The records whose memory is their file's fields in another order or with
// padding (biq/game_rules.h, biq/map_objects.h): each one's size and its
// fields' places in the object in the file's order. GAME is of the newer format.
const GAME_FIELDS: [Mapped; 26] = [
    Span(0x00, 8), Count(0x10), Array, Span(0x14, 0x30), Span(0x44, 0x38), Span(0xB4, 0x1450), Array, Span(0x7C, 0x30),
    Span(0xB0, 4), Span(0x1A72, 1), Span(0x1504, 0x500), Span(0x1A04, 0x64), Span(0x1A68, 4), Span(0x1A73, 0x104),
    Span(0x1B77, 1), Span(0x1B78, 0x18), Span(0x1B94, 4), Span(0x1B98, 0x104), Span(0x1A6C, 4), Span(0x1A70, 1),
    Span(0xAC, 4), Span(0x1A71, 1), Span(0x1C9C, 1), Span(0x1B90, 4), Span(0x1CA0, 4), Span(0x30F4, 0xC),
];
const CITY_FIELDS: [Mapped; 6] = [Span(0x00, 0x1A), Span(0x1C, 4), Count(0x28), Array, Span(0x24, 4), Span(0x2C, 0x1C)];
const UNIT_FIELDS: [Mapped; 2] = [Span(0x00, 0x75), Span(0x78, 4)];
const CLNY_FIELDS: [Mapped; 1] = [Span(0x00, 0x14)];
const SLOC_FIELDS: [Mapped; 1] = [Span(0x00, 0x10)];

fn mapped_table(tag: &str) -> (usize, &'static [Mapped]) {
    match tag {
        "GAME" => (0x3100, &GAME_FIELDS),
        "CITY" => (0x48, &CITY_FIELDS),
        "UNIT" => (0x7C, &UNIT_FIELDS),
        "CLNY" => (0x14, &CLNY_FIELDS),
        "SLOC" => (0x10, &SLOC_FIELDS),
        _ => panic!("{tag} is no mapped section"),
    }
}

// A GAME record of before the multiplayer times ends before them: the reset's stay.
const GAME_MP_TIMES: (usize, [i64; 3]) = (0x30F4, [24, 3, 1]);

/// A record of MAPPED as its reader leaves it, but for its arrays' pointers,
/// and the arrays' ints; None for a record of another shape.
pub fn mapped(tag: &str, body: &[u8]) -> Option<(Vec<u8>, Vec<Vec<i64>>)> {
    let (size, fields) = mapped_table(tag);
    let mut m = vec![0; size];
    let (mut at, mut n, mut arrays) = (0, 0, Vec::new());
    for f in fields {
        match *f {
            Count(off) => {
                let v = i32_at(body, at)?;
                if !(0..=0x100).contains(&v) {
                    return None;
                }
                put_i32(&mut m, off, v);
                n = v as usize;
                at += 4;
            }
            Array => {
                arrays.push(ints_at(body, at, n)?);
                at += 4 * n;
            }
            Span(start, length) => {
                if tag == "GAME" && start == GAME_MP_TIMES.0 && at == body.len() {
                    for (k, v) in GAME_MP_TIMES.1.iter().enumerate() {
                        put_i32(&mut m, start + 4 * k, *v);
                    }
                    break;
                }
                if body.len() < at + length {
                    return None;
                }
                m[start..start + length].copy_from_slice(&body[at..at + length]);
                at += length;
            }
        }
    }
    (at == body.len()).then_some((m, arrays))
}

// A RACE record (biq/civilization.h): its lists of names, each after its count
// (city names of 24 bytes, leaders' of 32), the texts from 0x1c to 0x90c, then
// its numbers in the file's order (the lists' counts are among the object's
// dwords, not the file's).
pub const CIVILIZATION_SIZE: usize = 0x974;
#[derive(Clone, Copy)]
enum RaceField {
    List(usize),
    Span(usize, usize),
}
const CIVILIZATION_FIELDS: [RaceField; 10] = [
    RaceField::List(24), RaceField::List(32), RaceField::Span(0x1C, 0x8F0), RaceField::Span(0x90C, 0x1C),
    RaceField::Span(0x930, 8), RaceField::Span(0x938, 0x10), RaceField::Span(0x948, 0x1C), RaceField::Span(0x964, 4),
    RaceField::Span(0x968, 4), RaceField::List(32),
];

/// A GOVT record's fields and its relations, without host pointers.
pub fn government(body: &[u8]) -> Option<(Vec<u8>, Vec<u8>)> {
    let mut m = vec![0; 0x1E8];
    let mut at = 0;
    for (off, size) in [(0x0C, 0x18), (0x2C, 0x160), (0x18C, 0x10)] {
        if body.len() < at + size {
            return None;
        }
        m[off..off + size].copy_from_slice(&body[at..at + size]);
        at += size;
    }
    let n = i32_at(body, at)?;
    if !(0..=0x100).contains(&n) || body.len() < at + 4 + 12 * n as usize {
        return None;
    }
    put_i32(&mut m, 0x1B0, n);
    at += 4;
    let relations = body[at..at + 12 * n as usize].to_vec();
    at += 12 * n as usize;
    for (off, size) in [(0x1A0, 0x10), (0x1B4, 0x1C), (0x1D0, 0x18), (0x24, 8)] {
        if body.len() < at + size {
            return None;
        }
        m[off..off + size].copy_from_slice(&body[at..at + size]);
        at += size;
    }
    Some((m, relations))
}

/// A RACE record as its reader leaves it, but for its lists, whose names it
/// gives; None for a record of another shape.
pub fn civilization(body: &[u8]) -> Option<(Vec<u8>, Vec<Vec<u8>>)> {
    let mut m = vec![0; CIVILIZATION_SIZE];
    let (mut at, mut lists) = (0, Vec::new());
    for f in CIVILIZATION_FIELDS {
        match f {
            RaceField::List(n) => {
                let count = i32_at(body, at)?;
                if !(0..=0x400).contains(&count) || body.len() < at + 4 + count as usize * n {
                    return None;
                }
                lists.push(body[at + 4..at + 4 + count as usize * n].to_vec());
                at += 4 + count as usize * n;
            }
            RaceField::Span(off, n) => {
                if body.len() < at + n {
                    return None;
                }
                m[off..off + n].copy_from_slice(&body[at..at + n]);
                at += n;
            }
        }
    }
    if at != body.len() {
        return None;
    }
    // The reader's flavours from an older format's traits.
    let (traits, fmt) = (u32_at(&m, 0x948)?, i32_at(&m, 0x964)?);
    if fmt == 0 {
        if traits & 0x7F00 != 0 {
            let flavours = u32_at(&m, 0x960)? | (traits >> 8 & 0x7F);
            put_i32(&mut m, 0x948, traits & !0x7F00);
            put_i32(&mut m, 0x960, flavours);
        }
        put_i32(&mut m, 0x964, 3);
    }
    Some((m, lists))
}

// A TERR record (biq/terrain.h): its resources' count and bits, then its
// fields in the file's order (a dword that nothing keeps before the flags).
pub const TERRAIN_SIZE: usize = 0xF0;
const TERRAIN_FIELDS: [(Option<usize>, usize); 12] = [
    (Some(0x0C), 0x40), (Some(0x4C), 0x14), (Some(0x64), 0xC), (Some(0x70), 8), (Some(0x78), 8), (Some(0x80), 4),
    (Some(0x84), 1), (Some(0x88), 0x20), (Some(0xA8), 0x40), (None, 4), (Some(0xE8), 4), (Some(0xEC), 4),
];

/// A TERR record of the current format as its reader leaves it, but for its
/// resources' bits, which it gives; None for another shape.
pub fn terrain(body: &[u8]) -> Option<(Vec<u8>, Vec<u8>)> {
    let mut m = vec![0; TERRAIN_SIZE];
    let n = i32_at(body, 0)?;
    if !(0..=0x100).contains(&n) {
        return None;
    }
    put_i32(&mut m, 0x60, n);
    let mut at = 4 + ((n as usize + 7) >> 3);
    // Past the record's end the first field's length check below says None.
    let bits = body.get(4..at).unwrap_or(&[]).to_vec();
    for (off, size) in TERRAIN_FIELDS {
        if body.len() < at + size {
            return None;
        }
        if let Some(off) = off {
            m[off..off + size].copy_from_slice(&body[at..at + size]);
        }
        at += size;
    }
    (at == body.len()).then_some((m, bits))
}

/// A GAME record's object (mapped()) and its two arrays.
pub fn game_setup(body: &[u8]) -> Option<(Vec<u8>, Vec<i64>, Vec<i64>)> {
    let (m, mut arrays) = mapped("GAME", body)?;
    let second = arrays.pop()?;
    let first = arrays.pop()?;
    Some((m, first, second))
}

/// A section's records as their readers leave them in memory (DECODED), or
/// None where the record's shape is another; panics on a section that has none.
fn decoded(tag: &str, body: &[u8]) -> Option<Vec<u8>> {
    match tag {
        "GOVT" => government(body).map(|r| r.0),
        "LEAD" => leader(body).map(|r| r.0),
        "PRTO" => unit_type(body).map(|r| r.0),
        "RACE" => civilization(body).map(|r| r.0),
        "TERR" => terrain(body).map(|r| r.0),
        "CITY" | "UNIT" | "CLNY" | "SLOC" => mapped(tag, body).map(|r| r.0),
        _ => Some(memory(tag, body)),
    }
}

/// The spans of a record that the decoder sets (not the vectors and pointers
/// it leaves to its caller).
fn decoded_spans(tag: &str) -> Vec<(usize, usize)> {
    match tag {
        "GOVT" => vec![
            (0x0C, 0x18), (0x24, 8), (0x2C, 0x160), (0x18C, 0x10), (0x1A0, 0x10), (0x1B0, 4), (0x1B4, 0x1C), (0x1D0, 0x18),
        ],
        "LEAD" => vec![(0x04, 8), (0x0C, 0x28), (0x38, 4), (0x40, 0x28), (0x68, 1)],
        "PRTO" => vec![
            (0x04, 0xCA), (0xD0, UNIT_TYPE_FIELDS - 0xD0), (UNIT_TYPE_ENSLAVE, 4), (0x128, 1), (0x12C, 0xC),
        ],
        "RACE" => CIVILIZATION_FIELDS
            .iter()
            .filter_map(|f| if let RaceField::Span(off, n) = f { Some((*off, *n)) } else { None })
            .collect(),
        "TERR" => std::iter::once((0x60, 4))
            .chain(TERRAIN_FIELDS.iter().filter_map(|(off, n)| off.map(|o| (o, *n))))
            .collect(),
        "CITY" | "UNIT" | "CLNY" | "SLOC" => mapped_table(tag)
            .1
            .iter()
            .filter_map(|f| match f {
                Count(at) => Some((*at, 4)),
                Span(off, n) => Some((*off, *n)),
                Array => None,
            })
            .collect(),
        "VER#" => panic!("no decoder of VER#"),
        _ => vec![(0, simple_size(tag).unwrap_or_else(|| panic!("no decoder of {tag}")))],
    }
}

// int.from_bytes: no bytes make 0.
fn number(b: &[u8], signed: bool) -> i64 {
    let mut word = [if signed && b.last().is_some_and(|l| l & 0x80 != 0) { 0xFF } else { 0 }; 8];
    word[..b.len()].copy_from_slice(b);
    i64::from_le_bytes(word)
}

type Cache = RwLock<Option<HashMap<(&'static str, usize, usize, bool), &'static [i64]>>>;
static FIELD_VALUES: Cache = RwLock::new(None);
static NESTED_VALUES: Cache = RwLock::new(None);

// Python's functools.cache: each distinct field's list is made once and kept.
fn cached(
    cache: &Cache,
    key: (&'static str, usize, usize, bool),
    make: impl FnOnce() -> Vec<i64>,
) -> &'static [i64] {
    if let Some(v) = cache.read().expect("no writer panics").as_ref().and_then(|m| m.get(&key)) {
        return v;
    }
    let made: &'static [i64] = Vec::leak(make());
    *cache.write().expect("no writer panics").get_or_insert_with(HashMap::new).entry(key).or_insert(made)
}

/// The values that the real scenarios' records of the section hold in the
/// field at `offset` (`size` bytes), as their reader leaves it in memory;
/// none where the decoder does not set the field.
pub fn field_values(tag: &'static str, offset: usize, size: usize, signed: bool) -> &'static [i64] {
    cached(&FIELD_VALUES, (tag, offset, size, signed), || {
        let spans = decoded_spans(tag);
        if !spans.iter().any(|(lo, n)| *lo <= offset && offset + size <= lo + n) {
            return Vec::new();
        }
        let mut out = Vec::new();
        for body in file_records(tag) {
            if let Some(m) = decoded(tag, body) {
                if offset + size <= m.len() {
                    out.push(number(&m[offset..offset + size], signed));
                }
            }
        }
        out
    })
}

/// A value of the field that a real scenario's record of the section holds
/// (field_values), or `default` where the install has none.
pub fn field_value(
    rng: &mut Random,
    tag: &'static str,
    offset: usize,
    size: usize,
    signed: bool,
    default: Option<i64>,
) -> Result<i64, GenError> {
    let values = field_values(tag, offset, size, signed);
    if values.is_empty() {
        return default
            .ok_or_else(|| GenError::Invalid(format!("no {tag} records in the install for the field at {offset:#x}")));
    }
    Ok(rng.choice(values))
}

/// The values that the real scenarios' records hold in the field at `offset`
/// of each element of the array `key`: the arrays that a section's records
/// point to, by the record's base of their elements (NESTED).
pub fn nested_values(key: &'static str, offset: usize, size: usize, signed: bool) -> &'static [i64] {
    let stride = nested_stride(key).unwrap_or_else(|| panic!("{key} is no nested array"));
    cached(&NESTED_VALUES, (key, offset, size, signed), || {
        let mut out = Vec::new();
        for body in file_records("LEAD") {
            let Some((_, units, techs)) = leader(body) else { continue };
            let data = if stride == 8 { units } else { techs };
            let mut at = 0;
            while at + stride <= data.len() {
                // A slice past the end is short, as Python's.
                out.push(number(&data[at + offset..(at + offset + size).min(data.len())], signed));
                at += stride;
            }
        }
        out
    })
}

/// NESTED's keys.
pub const NESTED: [&str; 2] = ["scenario.leaders[].start_units[]", "scenario.leaders[].start_techs[]"];

fn nested_stride(key: &str) -> Option<usize> {
    match key {
        "scenario.leaders[].start_units[]" => Some(8),
        "scenario.leaders[].start_techs[]" => Some(4),
        _ => None,
    }
}
