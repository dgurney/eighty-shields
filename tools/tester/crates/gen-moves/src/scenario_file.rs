//! scenario_file.py: the scenario object that the loader and the load sequence read a file into,
//! their request masks and the BIQ files of the stdio world, the scenario that the writer writes,
//! and the scenario in a saved game. The kinds are described in scenario_file.py's docstring.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State, Where};
use civ3_gen_checks::{ranges, real_biq};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_rules::{biq, rules, sections};
use civ3_gen_stubs::files_stubs::{
    ATTR_ARCHIVE, ATTR_DIRECTORY, ATTR_READONLY, FILE_SIZE, FS_FAIL, FS_MAP_FAIL, FS_VIEW_FAIL, F_ATTR, F_CAP, F_DATA, F_NAME,
    F_SIZE, F_TYPE, NAME_MAX, NFILES, TYPE_DISK,
};
use civ3_gen_units::read32;
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::files::{self, World};
use std::borrow::Cow;

// The scenario's fields that the code here uses (civ3/include/civ3/game/scenario.h).
const RULES_KIND: i64 = 0x1C;
const RULES_FILE: i64 = 0x1F;
const FIRST_HUMAN_PLAYER: i64 = 0x86C;
const LEADER_COUNT: i64 = 0x8A4;
const SECTIONS_LOADED: i64 = 0x848;
const MAJOR: i64 = 0x8CC + 0xC;

type Tag = [u8; 4];
type Version = (i64, i64);
type Mask = [i64; 5];

const MAGICS: [&Tag; 3] = [b"BIC ", b"BICX", b"BICQ"];
// BITS' keys, in its order: the first sixteen are the rules' sections, at least one of which a
// file of default rules has, so that the sequence's load of them does not load the default rules
// again.
const SECTION_TAGS: [&Tag; 27] = [
    b"BLDG", b"CTZN", b"CULT", b"DIFF", b"ERAS", b"ESPN", b"EXPR", b"GOOD", b"GOVT", b"RULE", b"PRTO", b"RACE", b"TECH", b"TERR",
    b"TFRM", b"WSIZ", b"FLAV", b"CITY", b"CLNY", b"SLOC", b"UNIT", b"WMAP", b"CONT", b"TILE", b"WCHR", b"GAME", b"LEAD",
];
const RULES: &[&Tag] = {
    let (rules, _) = SECTION_TAGS.split_at(16);
    rules
};
const FLAV: &Tag = b"FLAV";
// The mask of the load sequence's load of the default rules: every rules section and FLAV, and
// nothing else.
const RULES_MASK: Mask = [M32, 0, 0, 0, 0];
// The masks of biqfile-mask's edge states, the last of random words.
const MASKS: [Option<Mask>; 9] = [
    Some([M32; 5]),
    Some([0; 5]),
    Some([M32, 0, 0, 0, 0]),
    Some([M32, M32, M32, 0, 0]),
    Some([0, M32, 0, 0, 0]),
    Some([0, 0, M32, 0, 0]),
    Some([0, 0, 0, 0, M32]),
    Some([0x10000, 0, 0, 0, 0]),
    None,
];
// The files of biqfile-path's edge states.
const PATHS: [&str; 13] = [
    "few", "all", "cut-at-section", "cut-in-record", "bad-major", "old", "magic-only", "short", "bad-magic", "no-rules-default",
    "no-rules", "bic-in-tmp", "none",
];
const PATH_WEIGHTS: [f64; 13] = [4.0, 2.0, 2.0, 2.0, 1.0, 2.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0];
const DEFAULT_FILES: [&[u8]; 2] = [b"conquests.biq", b"civ3F.bix"];
// The bytes of a file past which no section is added: the data region holds the scenario and the
// world too.
const BUDGET: usize = 0x900;
const MB: &[u8] = b"conquests.mb";
const NO_FILE: &[u8] = b"z.biq";
const BIC_IN_TMP: &[u8] = b"bic__in_.tmp";
// The scenario's file of default rules: none, mostly, or one of the world.
const RULES_FILES: [&[u8]; 5] = [b"", b"", b"", b"r.bic", b"conquests.biq"];
// The scenario's own names of the main file, which the sequence takes the scenario's name from.
const NAMES: [&[u8]; 6] = [b"s.biq", b"d\\s.biq", b"s", b".biq", b"a.b.biq", b"S.BIQ"];

/// How a WRITTEN section's record is made.
#[derive(Clone, Copy)]
enum Written {
    Government,
    UnitType,
    Civilization,
    Terrain,
    /// A real scenario's record of the tag, where the install has them.
    Simple(&'static str),
    /// sections.py's object of that name.
    Object(&'static str),
}

// The count and array of each section of an array of records that the writer writes, those whose
// counts sections.py's scenario leaves as random bytes, with a record's size. sections.py's follow
// them (WRITTEN).
const WRITTEN_OWN: [(i64, i64, i64, Written); 8] = [
    (0x878, 0xBA4, 0x110, Written::Simple("BLDG")),
    (0x880, 0xBA8, 0x80, Written::Simple("CTZN")),
    (0x89C, 0x3CCC, 0x5C, Written::Simple("GOOD")),
    (0x8A0, 0x3CD0, 0x1E8, Written::Government),
    (0x8A8, 0x3CD8, 0x138, Written::UnitType),
    (0x8AC, 0x3CC8, 0x974, Written::Civilization),
    (0x8B4, 0x3E18, 0x74, Written::Simple("TECH")),
    (0x8BC, 0x3E20, 0xF0, Written::Terrain),
];

// The GAME and RULE objects, which the writer writes from the scenario, and the pointer to FLAV's.
const GAME_OBJECT: i64 = 0xBC8;
const RULES_OBJECT: i64 = 0x3CDC;
const FLAVORS: i64 = 0x3E2C;
// The counts of biqfile-written's edge states: none, one and a few records of every section;
// never negative, which no file's count the editor wrote is.
const WRITTEN_COUNTS: [i64; 4] = [0, 1, 3, 2];

// What the world has of a temporary file in the edge states: none (0, as a free record's
// attributes are), a file, a read-only one, a directory.
const TEMP_FILES: [i64; 4] = [0, ATTR_ARCHIVE, ATTR_ARCHIVE | ATTR_READONLY, ATTR_DIRECTORY];
// The capacity of bic__out.tmp's record at most: a roomy world's, which the copy has room for
// beside the writer's scenario.
const OUT_CAP: i64 = files::ROOMY_CAP;
// The scenario's biq_size in biqfile-embedded's edge states, of the capacity of the file it goes
// to, which CAP and OVER stand for.
const CAP: i64 = -1;
const OVER: i64 = -2;
const EMBEDDED_SIZES: [i64; 6] = [0, 1, CAP, OVER, 0x80000000, M32];
// The fields of the scenario that its "BIC " record holds (DataIO's block, 0x124 to 0x32f) and
// that the code around it reads.
const BIQ_SIZE: usize = 0x124;
const PATH: usize = 0x128;
const FILE: usize = 0x22C;
const RECORD_END: usize = 0x333;
const BLOCK: i64 = (FILE + 0x104 - BIQ_SIZE) as i64;
const PATHS_OF_RECORDS: [&[u8]; 3] = [b"Conquests\\", b"Scenarios\\s\\", b""];
// The record's edge states: its block's size and FOURCC, and its folder.
#[derive(Clone, Copy, PartialEq)]
enum Folder {
    Same,
    Case,
    Other,
}
const RECORD_EDGES: [(i64, bool, Folder); 7] = [
    (BLOCK, true, Folder::Same),
    (BLOCK, true, Folder::Case),
    (BLOCK, true, Folder::Other),
    (BLOCK - 1, true, Folder::Same),
    (BLOCK + 4, true, Folder::Other),
    (0, true, Folder::Same),
    (BLOCK, false, Folder::Other),
];
// The bits of the sections loaded that a load sets, by word.
const LOADED_BITS: [i64; 5] = [0x1FFFF, 0xFF, 0x3, 0, 0x1];

// The order the kinds are made in: the scenario's version and the mask before the file, whose CULT
// and FLAV sections depend on them; the temporary files before the sizes that their files' capacity
// decides, and the scenario before its record.
const ORDER: &[&str] = &[
    "biqfile-scenario", "biqfile-written", "biqfile-mask", "biqfile-path", "biqfile-title", "biqfile-description", "biqfile-in-name",
    "biqfile-out-name", "biqfile-embedded", "biqfile-data", "biqfile-copy", "biqfile-record-scenario", "biqfile-record",
];

/// `ctx["biqfile"]`, with the defaults that Python's `.get`s give.
#[derive(Clone)]
struct Biqfile {
    version: Version,
    mask: Mask,
    rules_file: &'static [u8],
    in_cap: i64,
    out_cap: i64,
    embedded: i64,
    record_path: &'static [u8],
}

impl Default for Biqfile {
    fn default() -> Biqfile {
        Biqfile { version: (12, 8), mask: [M32; 5], rules_file: b"", in_cap: 0, out_cap: 0, embedded: 0, record_path: b"" }
    }
}

fn biqfile(ctx: &mut Ctx) -> &mut Biqfile {
    ctx.get_or_insert_with(Biqfile::default)
}

fn d(v: i64) -> [u8; 4] {
    ((v & M32) as u32).to_le_bytes()
}

fn f32_of(x: f64) -> f64 {
    x as f32 as f64
}

/// The version as the loader computes it on the x87, with 53 bits: `minor` unsigned, times 0.01f,
/// plus `major` signed.
fn version_value(major: i64, minor: i64) -> f64 {
    let signed = if major & 0x80000000 != 0 { major - (1 << 32) } else { major };
    minor as f64 * f32_of(0.01) + signed as f64
}

/// A field of n bytes without a NUL (biq.text has a name and NULs).
fn unterminated(rng: &mut Random, n: usize) -> Vec<u8> {
    (0..n).map(|_| rng.choice(b"abcXYZ ")).collect()
}

#[derive(Clone, Copy)]
enum Length {
    Whole,
    AtField,
    InField,
    Longer,
}

/// A record of the fields: its length and as many bytes, its fields' (whole), cut at a field, or
/// with bytes after them (longer).
fn record(rng: &mut Random, fields: &[Vec<u8>], length: Length) -> Vec<u8> {
    let mut body = fields.concat();
    match length {
        Length::AtField => {
            let k = rng.randrange_to(fields.len() as i64 + 1) as usize;
            body = fields[..k].concat();
        }
        Length::InField => {
            // Inside a field of a word at most: a reader skips a wider field (a name) that the
            // record has too few bytes left for, and takes what is left of it for the fields after,
            // such as a city's count of buildings, which it then allocates and fills.
            let small: Vec<usize> = (0..fields.len()).filter(|i| (1..=4).contains(&fields[*i].len())).collect();
            if !small.is_empty() {
                let k = rng.choice(&small);
                let before: usize = fields[..k].iter().map(Vec::len).sum();
                let cut = before + rng.randrange_to(fields[k].len() as i64) as usize;
                body.truncate(cut);
            }
        }
        Length::Longer => {
            let n = rng.randrange(1, 9);
            body.extend(rng.randbytes(n as usize));
        }
        Length::Whole => {}
    }
    let mut out = d(body.len() as i64).to_vec();
    out.extend(body);
    out
}

fn length_kind(rng: &mut Random) -> Length {
    let kinds = [Length::Whole, Length::AtField, Length::InField, Length::Longer];
    rng.choices_weighted(&kinds, &[6.0, 1.0, 1.0, 1.0], 1)[0]
}

fn inline_fields(rng: &mut Random, fmt: &str) -> Vec<Vec<u8>> {
    match fmt {
        "TECH" | "CTZN" => {
            let case = rng.choices_weighted(&[0, 1, 2], &[6.0, 2.0, 1.0], 1)[0];
            biq::fields(rng, fmt, case, false)
        }
        "resource" => rules::resource_fields(rng),
        _ => {
            let f = sections::format(fmt);
            let counts: Vec<(char, i64)> = sections::format_keys(f).into_iter().map(|k| (k, rng.randrange_to(4))).collect();
            sections::record_bytes(rng, f, &counts)
        }
    }
}

/// The format of a section the loader reads itself (INLINE).
fn inline_format(tag: &Tag) -> Option<&'static str> {
    Some(match tag {
        b"GOOD" => "resource",
        b"TECH" => "TECH",
        b"CTZN" => "CTZN",
        b"EXPR" => "experience",
        b"ERAS" => "era",
        b"CULT" => "culture",
        b"SLOC" => "start_location",
        b"CLNY" => "colony",
        b"CITY" => "city",
        _ => return None,
    })
}

/// A BIQ file being made: its bytes, where a cut may go, and the version its VER# sections leave,
/// starting from the scenario's; none once a cut falls inside a VER# section, whose reader then
/// keeps what fread put of a field the file ends inside.
struct BiqFile {
    version: Option<Version>,
    mask: Mask,
    data: Vec<u8>,
    sections: Vec<usize>,
    records: Vec<(usize, usize)>,
    // Each VER# section's span and the version before it, by which a cut gives back the version
    // that the file's sections before it leave.
    versions: Vec<(usize, usize, Option<Version>)>,
}

impl BiqFile {
    fn new(version: Version, mask: Mask) -> BiqFile {
        BiqFile { version: Some(version), mask, data: Vec::new(), sections: Vec::new(), records: Vec::new(), versions: Vec::new() }
    }

    fn section(&mut self, rng: &mut Random, tag: &Tag, count: i64, records: &[Vec<u8>], padded: bool) {
        self.data.extend(tag);
        if padded {
            self.data.extend(rng.randbytes(8));
        }
        self.data.extend(d(count));
        for r in records {
            self.records.push((self.data.len(), self.data.len() + r.len()));
            self.data.extend(r);
        }
        self.sections.push(self.data.len());
    }

    fn add(&mut self, rng: &mut Random, tag: &Tag) {
        if self.data.len() > BUDGET {
            return;
        }
        if tag == b"VER#" {
            let major = rng.choice(&[12, 12, 11, 4, 3, 2]);
            let minor = rng.choice(&[8, 3, 2, 0, 99]);
            self.add_version(rng, major, minor);
            return;
        }
        if tag == b"GAME" {
            // Cut before the search folders: whole, the record is 7 KiB, which the data region has
            // no room for beside the scenario (its reader's tests have whole ones).
            let c = rng.randrange_to(4);
            let fields = sections::record_bytes(rng, sections::format("game"), &[('c', c)]);
            // Not longer than its fields: the reader would take the bytes after them for the fields
            // that follow, such as the count of playable civilizations, which it allocates and fills.
            let kind = length_kind(rng);
            let keep = rng.randrange_to(18) as usize;
            let kind = if matches!(kind, Length::Longer) { Length::Whole } else { kind };
            let rec = record(rng, &fields[..keep.min(fields.len())], kind);
            // A skipped GAME section's count is its one record's, as the loader walks it by the count.
            let count = if self.mask[2] & 1 != 0 { rng.choice(&[1, 1, 0, 2]) } else { 1 };
            self.section(rng, tag, count, &[rec], false);
            return;
        }
        let mut n = rng.choices_weighted(&[0, 1, 2, 3, 4, M32], &[1.0, 3.0, 3.0, 2.0, 2.0, 1.0], 1)[0];
        if (tag == b"EXPR" || tag == b"ERAS") && rng.random() < 0.5 {
            n = 4;
        }
        let count = if n != M32 { n } else { 0 };
        let recs: Vec<Vec<u8>> = (0..count)
            .map(|_| match inline_format(tag) {
                Some(fmt) => {
                    let fields = inline_fields(rng, fmt);
                    let length = length_kind(rng);
                    record(rng, &fields, length)
                }
                None => {
                    let k = rng.randrange_to(0x20);
                    let mut r = d(k).to_vec();
                    r.extend(rng.randbytes(k as usize));
                    r
                }
            })
            .collect();
        let (major, minor) = self.version.expect("no section is added after a cut");
        let padded = tag == b"CULT" && version_value(major, minor) < 4.0;
        self.section(rng, tag, n, &recs, padded);
    }

    fn add_version(&mut self, rng: &mut Random, major: i64, minor: i64) {
        let fields = vec![rng.randbytes(4), d(0).to_vec(), d(major).to_vec(), d(minor).to_vec(), biq::text(rng, 0x280), biq::text(rng, 0x40)];
        let kinds = [Length::Whole, Length::AtField, Length::Longer];
        let length = rng.choices_weighted(&kinds, &[6.0, 2.0, 1.0], 1)[0];
        let rec = record(rng, &fields, length);
        // The fields its reader reads (biq::read_version), after its reset to 12.8.
        let mut left = i64::from(u32::from_le_bytes([rec[0], rec[1], rec[2], rec[3]]));
        let mut got = (12, 8);
        if left >= 4 {
            left -= 4;
            if left > 4 {
                left -= 4;
            }
            if left >= 4 {
                got.0 = major;
                left -= 4;
                if left >= 4 {
                    got.1 = minor;
                }
            }
        }
        let (start, before) = (self.data.len(), self.version);
        self.version = Some(got);
        let count = rng.choice(&[1, 1, 1, 0, 2]);
        self.section(rng, b"VER#", count, &[rec], false);
        self.versions.push((start, self.data.len(), before));
    }

    /// The file cut after a section, or inside a record, past its length: the loader reads a
    /// record's length into a local and walks a section it skips by it unchecked, so a file that
    /// ends before the length's last byte has it take what its frame held there.
    fn cut(&mut self, rng: &mut Random, inside_record: bool) {
        let records: Vec<(usize, usize)> = self.records.iter().copied().filter(|(lo, hi)| *hi > lo + 4).collect();
        if !inside_record && !self.sections.is_empty() {
            let at = rng.choice(&self.sections);
            self.data.truncate(at);
        } else if inside_record && !records.is_empty() {
            let (lo, hi) = rng.choice(&records);
            let at = rng.randrange((lo + 4) as i64, hi as i64) as usize;
            self.data.truncate(at);
        } else {
            return;
        }
        // The version the sections before the cut leave.
        let end = self.data.len();
        for (start, stop, before) in self.versions.iter().rev() {
            if *stop <= end {
                break;
            }
            self.version = *before;
            if *start < end {
                self.version = None;
                break;
            }
        }
    }
}

/// n sections' tags in any order: known ones mostly, now and then an unknown one; FLAV only where
/// the mask does not have it.
fn tags(rng: &mut Random, mask: &Mask, n: i64) -> Vec<Tag> {
    let known: Vec<&Tag> = SECTION_TAGS.iter().copied().filter(|t| *t != FLAV || mask[0] & 0x10000 == 0).collect();
    (0..n)
        .map(|_| {
            if rng.random() < 0.92 {
                *rng.choice(&known)
            } else {
                std::array::from_fn(|_| rng.choice(b"QZXJ"))
            }
        })
        .collect()
}

/// A file of the kind (PATHS), and the version its sections leave.
fn biq_file(rng: &mut Random, version: Version, mask: Mask, kind: &str) -> (Vec<u8>, Option<Version>) {
    let mut f = BiqFile::new(version, mask);
    let mut magic: [u8; 4] = *rng.choice(&MAGICS);
    if kind == "bad-magic" {
        // Python's tuple draws its last item before the choice.
        let drawn = rng.randbytes(4);
        let last: [u8; 4] = [drawn[0], drawn[1], drawn[2], drawn[3]];
        magic = rng.choice(&[*b"BICY", *b"bic ", *b"CIV3", last]);
    }
    f.data.extend(magic);
    if kind == "magic-only" || kind == "bad-magic" {
        let mut out = f.data;
        if kind == "bad-magic" {
            let n = rng.randrange_to(8);
            out.extend(rng.randbytes(n as usize));
        }
        return (out, f.version);
    }
    if kind == "short" {
        let n = rng.randrange_to(4) as usize;
        return (f.data[..n].to_vec(), f.version);
    }
    if kind == "no-rules-default" || kind == "no-rules" {
        if rng.random() < 0.5 {
            let major = rng.choice(&[12, 11]);
            f.add_version(rng, major, 8);
        }
        let n = rng.randrange_to(4);
        for t in tags(rng, &mask, n) {
            if !RULES.contains(&&t) {
                f.add(rng, &t);
            }
        }
        return (f.data, f.version);
    }
    if kind == "bad-major" {
        let major = rng.choice(&[13, 1, 0, M32, 0x80000000]);
        f.add_version(rng, major, 8);
    } else if kind == "old" {
        let major = rng.choice(&[3, 2]);
        let minor = rng.choice(&[99, 5, 0]);
        f.add_version(rng, major, minor);
        f.add(rng, b"CULT");
    } else if rng.random() < 0.7 {
        f.add(rng, b"VER#");
    }
    if kind == "all" {
        let mut order: Vec<Tag> = SECTION_TAGS.iter().map(|t| **t).collect();
        order.push(*b"QQQQ");
        rng.shuffle(&mut order);
        for t in order {
            if &t != FLAV || mask[0] & 0x10000 == 0 {
                f.add(rng, &t);
            }
        }
    } else {
        let n = if kind != "few" { rng.randrange(1, 7) } else { rng.randrange(1, 4) };
        for t in tags(rng, &mask, n) {
            f.add(rng, &t);
        }
    }
    if (kind == "bad-major" || kind == "old") && rng.random() < 0.5 {
        f.add(rng, b"CULT");
    }
    if kind == "cut-at-section" {
        f.cut(rng, false);
    } else if kind == "cut-in-record" {
        f.cut(rng, true);
    } else if kind != "few" && kind != "all" && rng.random() < 0.2 {
        let inside = rng.choice(&[false, true]);
        f.cut(rng, inside);
    }
    (f.data, f.version)
}

/// A file of default rules: a few sections, a rules one among them, for the load sequence's load of
/// them, with its mask (RULES_MASK) and the version that the main file left (where it is not known,
/// the file's VER# sets it first).
fn rules_file(rng: &mut Random, version: Option<Version>) -> Vec<u8> {
    let mut f = BiqFile::new(version.unwrap_or((12, 8)), RULES_MASK);
    f.data.extend(*rng.choice(&MAGICS));
    if version.is_none() || rng.random() < 0.5 {
        f.add(rng, b"VER#");
    }
    // The list is whole before the first of them is added.
    let first = **rng.choice_ref(RULES);
    let n = rng.randrange_to(3);
    let rest = tags(rng, &RULES_MASK, n);
    f.add(rng, &first);
    for t in rest {
        f.add(rng, &t);
    }
    f.data
}

/// The world's record i a disk file of `name` holding `data`: in the record's room where it fits,
/// else in a block of its own, with bytes after it that a read must not reach.
fn put_file(rng: &mut Random, lay: &mut Layout, st: &mut State, w: &mut World, i: usize, name: &'static [u8], data: &[u8]) -> Result<(), GenError> {
    let (mut at, _, mut cap) = w.records[i];
    let size = data.len() as i64;
    if size > cap || at == 0 {
        cap = size + rng.choice(&[0, 0x10]);
        at = lay.place(rng, size + 0x10, 0)?;
    }
    if !data.is_empty() {
        st.write(at, data);
    }
    let mut rec = vec![0u8; FILE_SIZE as usize];
    rec[F_NAME as usize..F_NAME as usize + name.len()].copy_from_slice(name);
    debug_assert!(name.len() as i64 <= NAME_MAX);
    for (off, v) in [(F_ATTR, ATTR_ARCHIVE), (F_SIZE, size), (F_DATA, at), (F_CAP, cap), (F_TYPE, TYPE_DISK)] {
        rec[off as usize..off as usize + 4].copy_from_slice(&d(v));
    }
    st.write(w.fs + i as i64 * FILE_SIZE, &rec);
    w.files[i] = (Cow::Borrowed(name), ATTR_ARCHIVE, size);
    w.records[i] = (at, size, cap);
    Ok(())
}

fn string(rng: &mut Random, lay: &mut Layout, st: &mut State, s: &[u8]) -> Result<i64, GenError> {
    let align = rng.randrange_to(4);
    let a = lay.place(rng, s.len() as i64 + 1, align)?;
    let mut bytes = s.to_vec();
    bytes.push(0);
    st.write(a, &bytes);
    Ok(a)
}

fn loaded_kinds(rng: &mut Random) -> [u8; 3] {
    let kind = rng.choice(&[0u8, 1, 1, 2]);
    let loaded = if rng.random() < 0.5 { kind } else { rng.choice(&[0, 1, 2]) };
    [kind, loaded, rng.choice(&[0, 1, 1])]
}

// Why a scenario has civ3F.bix's rules or a first human leader past its first (ranges.reached).
const RULES_KIND_2: &str = "civ3F.bix's default rules (scenario.h's rules_kind 2)";
const LATER_LEADER: &str = "a scenario's first human leader past its first";

/// The default rules' kinds (RULES_KIND, the kind loaded last and whether that load worked).
fn write_kinds(rng: &mut Random, st: &mut State, obj: i64) {
    let kinds = loaded_kinds(rng);
    st.write(obj + RULES_KIND, &kinds);
    for k in 0..2 {
        if kinds[k] == 2 {
            ranges::reached(st, Where::Address(obj + RULES_KIND + k as i64), RULES_KIND_2, 1);
        }
    }
}

fn scenario(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let (obj, _) = sections::scenario_object(cx.rng, cx.lay, cx.st, edge)?;
    let (major, minor) = match edge {
        Some(e) => sections::VERSIONS[e],
        None if cx.rng.random() < 0.8 => cx.rng.choice(&sections::VERSIONS),
        None => {
            let major = cx.rng.randrange(2, 13);
            (major, cx.rng.randrange_to(100))
        }
    };
    cx.st.write(obj + MAJOR, &[d(major), d(minor)].concat());
    // The default rules it has (conquests.biq's, civ3F.bix's or others) and those the load sequence
    // loaded last, and whether that load worked.
    write_kinds(cx.rng, cx.st, obj);
    let rules_name: &'static [u8] = cx.rng.choice(&RULES_FILES);
    let mut field = rules_name.to_vec();
    field.push(0);
    cx.st.write(obj + RULES_FILE, &field);
    // The first human LEAD record of the scenario's, or -1.
    let leaders = read32(cx.st, obj + LEADER_COUNT);
    let first = if leaders != 0 { cx.rng.randrange(-1, leaders) } else { -1 };
    cx.st.write(obj + FIRST_HUMAN_PLAYER, &d(first));
    if first > 0 {
        ranges::reached(cx.st, Where::Address(obj + FIRST_HUMAN_PLAYER), LATER_LEADER, 4);
    }
    // The sections loaded, of their bits.
    let mut loaded = Vec::with_capacity(20);
    for m in LOADED_BITS {
        let v = if cx.rng.random() < 0.7 { cx.rng.getrandbits(32) & m } else { m * cx.rng.randrange_to(2) };
        loaded.extend(d(v));
    }
    cx.st.write(obj + SECTIONS_LOADED, &loaded);
    let c = biqfile(cx.ctx);
    c.version = (major, minor);
    c.rules_file = rules_name;
    Ok(obj)
}

fn written_record(rng: &mut Random, lay: &mut Layout, st: &mut State, how: Written, at: i64) -> Result<(), GenError> {
    let record = match how {
        Written::Government => biq::government_bytes(rng, lay, st, None, 0)?,
        Written::UnitType => rules::unit_type(rng, lay, st, None)?,
        Written::Civilization => biq::civilization_bytes(rng, lay, st, None, None)?,
        Written::Terrain => rules::terrain(rng, lay, st, None)?,
        Written::Simple(tag) => {
            let record = match real_biq::records(rng, tag, 1) {
                Some(mut r) => r.remove(0),
                None => rng.randbytes(real_biq::simple_size(tag).expect("a simple section")),
            };
            st.write(at, &record);
            return Ok(());
        }
        Written::Object(name) => sections::record_object_bytes(rng, lay, st, name, None)?,
    };
    st.write_sparse(at, &record);
    Ok(())
}

/// The scenario that the writer writes: every section's count small (each WRITTEN_COUNTS[edge] in
/// the edge states), its arrays as many records, with their own arrays and lists where they have
/// them, the RULE and GAME objects' arrays of a few elements or none, FLAV's object, the first human
/// player one of the LEAD records or -1, and the default rules' kinds.
fn written(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    // The arrays that sections.py's scenario places are replaced below: their room is given back.
    let mark = cx.lay.used().len();
    let (obj, _) = sections::scenario_object(cx.rng, cx.lay, cx.st, edge)?;
    cx.lay.truncate(mark + 1);
    let table = WRITTEN_OWN.into_iter().chain(sections::SECTIONS.iter().map(|s| {
        (sections::SCENARIO.offset(s.count, 0), sections::SCENARIO.offset(s.field, 0), s.size, Written::Object(s.name))
    }));
    let (rng, lay, st) = (&mut *cx.rng, &mut *cx.lay, &mut *cx.st);
    for (at, array, size, how) in table {
        let n = match edge {
            Some(e) => WRITTEN_COUNTS[e],
            None if rng.random() < 0.85 => rng.randrange_to(4),
            None => rng.choice(&WRITTEN_COUNTS),
        };
        st.write(obj + at, &d(n));
        let a = if n != 0 {
            let a = lay.place(rng, n * size, 0)?;
            for k in 0..n {
                written_record(rng, lay, st, how, a + k * size)?;
            }
            a
        } else {
            sections::random_array(rng, lay, st, 0, size)?
        };
        st.write(obj + array, &d(a));
    }
    // The RULE object's arrays, as section-object:rules has them.
    for (ptr, cnt, elem) in sections::RULES_ARRAYS {
        let n = rng.randrange_to(4);
        let a = if n != 0 && rng.random() < 0.9 { sections::random_array(rng, lay, st, n, elem)? } else { 0 };
        st.write(obj + RULES_OBJECT + ptr as i64, &d(a));
        st.write(obj + RULES_OBJECT + cnt as i64, &d(n));
    }
    // The GAME object's two arrays of its one count, as section-object:game has them.
    let game = sections::record_object_bytes(rng, lay, st, "game", None)?;
    st.write_sparse(obj + GAME_OBJECT, &game);
    // FLAV's vector as many as its count, as the game's always is: the write's insert copies an
    // allocator byte from below the writer's frame, which differs from the original's, and which
    // nothing reads.
    let flavors = biq::flavors(rng, lay, st, None, true)?;
    st.write(obj + FLAVORS, &d(flavors));
    // The first human LEAD record of the written ones, or -1.
    let leaders = read32(st, obj + LEADER_COUNT);
    let first = if leaders != 0 { rng.randrange(-1, leaders) } else { -1 };
    st.write(obj + FIRST_HUMAN_PLAYER, &d(first));
    if first > 0 {
        ranges::reached(st, Where::Address(obj + FIRST_HUMAN_PLAYER), LATER_LEADER, 4);
    }
    // By which the save asks for the rules' sections (the default rules loaded last) or not.
    write_kinds(rng, st, obj);
    Ok(obj)
}

fn mask(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let rng = &mut *cx.rng;
    let mut m = match edge {
        Some(e) => MASKS[e],
        None => rng.choice(&MASKS),
    };
    if m.is_none() || edge.is_none() && rng.random() < 0.4 {
        // Each tuple draws its last two items before the choice.
        m = Some(std::array::from_fn(|_| {
            let bits = rng.getrandbits(32);
            let one = 1 << rng.randrange_to(17);
            rng.choice(&[0, M32, bits, one])
        }));
    }
    let m = m.unwrap();
    biqfile(cx.ctx).mask = m;
    let a = cx.lay.place(cx.rng, 20, 0)?;
    let bytes: Vec<u8> = m.iter().flat_map(|x| d(*x)).collect();
    cx.st.write(a, &bytes);
    Ok(a)
}

/// `zlib.adler32`.
fn adler32(data: &[u8]) -> i64 {
    let (mut a, mut b) = (1u32, 0u32);
    for x in data {
        a = (a + u32::from(*x)) % 65521;
        b = (b + a) % 65521;
    }
    i64::from(b << 16 | a)
}

fn path(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let c = biqfile(cx.ctx).clone();
    let (rng, lay, st) = (&mut *cx.rng, &mut *cx.lay, &mut *cx.st);
    let w = cx.world.as_deref_mut().expect("a biqfile-path argument needs the stdio world");
    let kind = match edge {
        Some(e) => PATHS[e],
        None => rng.choices_weighted(&PATHS, &PATH_WEIGHTS, 1)[0],
    };
    let (data, left) = biq_file(rng, c.version, c.mask, kind);
    // No ReadFile fails: the loader does not check its reads, and after a failed one takes what its
    // frame held for the counts of the sections it then walks, which can keep it reading for a long
    // time; the reads' errors are the C runtime's tests'.
    st.write(w.fs + FS_FAIL, &[0; 4]);
    let mut slots: Vec<usize> = (0..NFILES as usize).collect();
    rng.shuffle(&mut slots);
    let mut name: &'static [u8] = match kind {
        "bic-in-tmp" => BIC_IN_TMP,
        "no-rules-default" => b"conquests.biq",
        _ => rng.choice(&NAMES),
    };
    if kind != "none" {
        put_file(rng, lay, st, w, slots.pop().unwrap(), name, &data)?;
    } else {
        name = NO_FILE;
    }
    // The files of the default rules, conquests.mb, and now and then another name the main file's
    // in another case.
    for other in DEFAULT_FILES.into_iter().chain([c.rules_file]) {
        if !other.is_empty() && other != name && !w.files.iter().any(|f| f.0.as_ref() == other) && rng.random() < 0.7 {
            let i = slots.pop().unwrap();
            let rules = rules_file(rng, left);
            put_file(rng, lay, st, w, i, other, &rules)?;
        }
    }
    let r = rng.random();
    if r < 0.8 {
        let sum = if r < 0.5 { adler32(&data) } else { adler32(&rng.randbytes(8)) };
        let mb = d(sum);
        let i = slots.pop().unwrap();
        let held: &[u8] = if rng.random() < 0.9 { &mb } else { &mb[..rng.randrange_to(4) as usize] };
        put_file(rng, lay, st, w, i, MB, held)?;
    }
    string(rng, lay, st, name)
}

/// The pointer to a temporary file's name, and the world's file of that name (TEMP_FILES), whose
/// capacity, or that of the record a new file takes (the first free one), ctx keeps (0 for none).
fn temp_name(cx: &mut Cx, base: &str, edge: Option<usize>) -> Result<i64, GenError> {
    let (rng, lay, st) = (&mut *cx.rng, &mut *cx.lay, &mut *cx.st);
    let w = cx.world.as_deref_mut().expect("a temporary file's name needs the stdio world");
    let out = base == "biqfile-out-name";
    let name: &'static [u8] = if out { b"bic__out.tmp" } else { BIC_IN_TMP };
    let attr = match edge {
        Some(e) => TEMP_FILES[e],
        None => rng.choices_weighted(&TEMP_FILES, &[4.0, 4.0, 1.0, 1.0], 1)[0],
    };
    let slots: Vec<usize> = (0..w.files.len())
        .filter(|i| {
            let n = w.files[*i].0.as_ref();
            n != BIC_IN_TMP && n != b"bic__out.tmp"
        })
        .collect();
    if attr != 0 && !slots.is_empty() {
        let i = rng.choice(&slots);
        let (_, _, cap) = w.records[i];
        let size = if attr & ATTR_DIRECTORY != 0 { 0 } else { files::file_size(rng, cap) };
        let bytes = rng.randbytes(size as usize);
        put_file(rng, lay, st, w, i, name, &bytes)?;
        if attr != ATTR_ARCHIVE {
            st.write(w.fs + i as i64 * FILE_SIZE + F_ATTR, &d(attr));
            w.files[i] = (Cow::Borrowed(name), attr, size);
        }
    }
    let held = w.files.iter().position(|f| f.0.as_ref() == name && f.1 != 0);
    let free = w.files.iter().position(|f| f.1 == 0);
    let found = held.or(free);
    // A save copies as much as its file holds: at most OUT_CAP, for which the copy has room beside
    // the scenario.
    if let Some(i) = found {
        if out && w.records[i].2 > OUT_CAP {
            let (at, size, _) = w.records[i];
            st.write(w.fs + i as i64 * FILE_SIZE + F_CAP, &d(OUT_CAP));
            w.records[i] = (at, size.min(OUT_CAP), OUT_CAP);
            if size > OUT_CAP {
                st.write(w.fs + i as i64 * FILE_SIZE + F_SIZE, &d(OUT_CAP));
            }
        }
    }
    let cap = found.map_or(0, |i| w.records[i].2);
    // Now and then the world's mappings, or their views, fail.
    if rng.random() < 0.1 {
        let which = rng.choice(&[FS_MAP_FAIL, FS_VIEW_FAIL]);
        st.write(w.fs + which, &d(1));
    }
    let a = string(rng, lay, st, name)?;
    let c = biqfile(cx.ctx);
    if out {
        c.out_cap = cap;
    } else {
        c.in_cap = cap;
    }
    Ok(a)
}

/// The scenario whose BIQ data a load copies to bic__in_.tmp: random bytes but its biq_size
/// (EMBEDDED_SIZES), which ctx keeps.
fn embedded(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let cap = biqfile(cx.ctx).in_cap;
    let size = match edge {
        Some(e) => EMBEDDED_SIZES[e],
        None if cx.rng.random() < 0.3 => cx.rng.choice(&EMBEDDED_SIZES),
        None => cx.rng.randrange(1, cap.max(1) + 1),
    };
    let size = match size {
        CAP => cap,
        OVER => cap + 1,
        other => other,
    };
    let mut data = Sparse::new(RECORD_END);
    data.put(BIQ_SIZE, &d(size));
    let a = cx.lay.place(cx.rng, data.len() as i64, 0)?;
    cx.st.write_sparse(a, &data);
    if size >= 0x80000000 {
        ranges::reached(
            cx.st,
            Where::Address(a + BIQ_SIZE as i64),
            "a saved game's \"BIC \" record: scenario_record_read (0x0059a2a0, civ3/game/biq/saved_scenario.cpp) reads its block, biq_size included, with dataio_read and checks no field of it, so a save gives any dword",
            4,
        );
    }
    biqfile(cx.ctx).embedded = size;
    Ok(a)
}

/// The scenario of a "BIC " record: random bytes but its FOURCC (its constructor's), the default
/// rules' kinds and whether the last load worked, and its folder and file; the edge states with the
/// default rules loaded last, with other rules, or with none of its own.
fn record_scenario(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let mut data = Sparse::new(RECORD_END);
    data.put(8, b"BIC ");
    let rng = &mut *cx.rng;
    let kinds = match edge {
        // The list's last tuple draws whichever is chosen.
        Some(e) => {
            let last = rng.getrandbits(1);
            [[1, 1, 1], [2, 1, 1], [0, 0, last]][e]
        }
        None => {
            let a = rng.choice(&[0, 1, 2]);
            let b = rng.choice(&[0, 1, 2]);
            [a, b, rng.getrandbits(1)]
        }
    };
    data.put(0x1C, &[kinds[0] as u8, kinds[1] as u8, kinds[2] as u8]);
    let path: &'static [u8] = rng.choice(&PATHS_OF_RECORDS);
    let mut field = path.to_vec();
    field.resize(0x104, 0);
    data.put(PATH, &field);
    let mut field = [path, b"s.biq"].concat();
    field.resize(0x104, 0);
    data.put(FILE, &field);
    let a = cx.lay.place(cx.rng, data.len() as i64, 0)?;
    cx.st.write_sparse(a, &data);
    ranges::reached(cx.st, Where::Address(a + 8), "the scenario's FOURCC, \"BIC \", whose 0x20434942 the record of real games took for an address", 4);
    for k in 0..2 {
        if kinds[k] == 2 {
            ranges::reached(
                cx.st,
                Where::Address(a + 0x1C + k as i64),
                "civ3F.bix's default rules (scenario.h's rules_kind 2), which a network game's set-up chooses (0x0054f5d0)",
                1,
            );
        }
    }
    biqfile(cx.ctx).record_path = path;
    Ok(a)
}

/// A "BIC " record (RECORD_EDGES), with room after it for the BIQ data's copies of the stubs.
fn record_bytes_of(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let kept = biqfile(cx.ctx).record_path;
    let rng = &mut *cx.rng;
    let (size, ours, folder) = match edge {
        Some(e) => RECORD_EDGES[e],
        None => {
            let size = rng.choice(&[BLOCK, BLOCK, BLOCK, BLOCK - 1, BLOCK + 4, 4, 0]);
            let ours = rng.random() < 0.9;
            (size, ours, rng.choice(&[Folder::Same, Folder::Same, Folder::Case, Folder::Other]))
        }
    };
    let mut path = match folder {
        Folder::Case => kept.iter().map(|b| if b.is_ascii_uppercase() { b.to_ascii_lowercase() } else { b.to_ascii_uppercase() }).collect(),
        Folder::Other => [rng.choice(&PATHS_OF_RECORDS), b"x\\"].concat(),
        Folder::Same => kept.to_vec(),
    };
    // The block random bytes but its folder, and the room after it, the driver's fill.
    let a = cx.lay.place(cx.rng, 8 + BLOCK + 0x20, 0)?;
    let mut head = if ours { b"BIC ".to_vec() } else { cx.rng.randbytes(4) };
    head.extend(d(size));
    cx.st.write(a, &head);
    path.resize(path.len().max(0x104), 0);
    cx.st.write(a + 8 + 4, &path);
    Ok(a)
}

fn words(data: &[u8]) -> Vec<i64> {
    data.chunks(4).map(|w| i64::from(u32::from_le_bytes([w[0], w[1], w[2], w[3]]))).collect()
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    // The loader, the writer and the saved scenario's code allocate their buffers, sections and
    // copies unchecked: the game would crash where an allocation failed.
    cx.ctx.allocations_hold = true;
    let base = k.base;
    if base == "biqfile-title" || base == "biqfile-description" {
        let n = if base == "biqfile-title" { 0x40 } else { 0x280 };
        let nul = match edge {
            Some(e) => e == 0,
            None => cx.rng.random() < 0.8,
        };
        let text = if nul { biq::text(cx.rng, n) } else { unterminated(cx.rng, n) };
        return Ok(Val::Words(words(&text)));
    }
    let a = match base {
        "biqfile-scenario" => scenario(cx, edge)?,
        "biqfile-written" => written(cx, edge)?,
        "biqfile-mask" => mask(cx, edge)?,
        "biqfile-embedded" => embedded(cx, edge)?,
        "biqfile-data" => {
            // Random bytes, the driver's fill, as are the copy's.
            let size = biqfile(cx.ctx).embedded;
            cx.lay.place(cx.rng, if size <= files::BIG_FILE { size } else { 0x10 }.max(1), 0)?
        }
        "biqfile-copy" => {
            let cap = biqfile(cx.ctx).out_cap;
            cx.lay.place(cx.rng, cap + 0x40, 0)?
        }
        "biqfile-record-scenario" => record_scenario(cx, edge)?,
        "biqfile-record" => record_bytes_of(cx, edge)?,
        "biqfile-in-name" | "biqfile-out-name" => temp_name(cx, base, edge)?,
        _ => path(cx, edge)?,
    };
    Ok(Val::Int(a))
}

pub fn module() -> Module {
    Module {
        name: "scenario_file",
        kinds: vec![
            // The scenario a load reads a file into: its stream's buffer and the sections' arrays
            // take a heap that the data region has no room for beside the scenario and the files.
            KindDecl::new("biqfile-scenario", sections::VERSIONS.len() as i64).wide(),
            KindDecl::new("biqfile-mask", MASKS.len() as i64),
            KindDecl::new("biqfile-path", PATHS.len() as i64).files(),
            KindDecl::new("biqfile-title", 2),
            KindDecl::new("biqfile-description", 2),
            KindDecl::new("biqfile-written", WRITTEN_COUNTS.len() as i64).wide(),
            KindDecl::new("biqfile-in-name", TEMP_FILES.len() as i64).files(),
            KindDecl::new("biqfile-out-name", TEMP_FILES.len() as i64).files(),
            KindDecl::new("biqfile-embedded", EMBEDDED_SIZES.len() as i64),
            KindDecl::new("biqfile-data", 1),
            KindDecl::new("biqfile-copy", 1),
            KindDecl::new("biqfile-record-scenario", 3),
            KindDecl::new("biqfile-record", RECORD_EDGES.len() as i64),
        ],
        looping: Some(Loop::Order(ORDER)),
        value: Some(value),
        ..Module::default()
    }
}
