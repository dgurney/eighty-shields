//! The values that real games give the hand-written functions' inputs, and the
//! overrides suite's check of its made-up states against them (the tester's
//! README, "Real values").
//!
//! The record: tools/tests/ranges.sh plays the golden master's sessions on a
//! shadow build (-DCIV3_SHADOW=ON) with CIV3R_RANGES (civ3/state/value_hash.cpp),
//! which records at every call of a hand-written function its registers eax, ecx
//! and edx, its first stack dwords and the globals that overrides.toml has the
//! tester set for it, and at each value hash and every so many calls, every
//! field of the game's state that the value walk reaches, by its base (a static
//! object, an element of an array in one, or an object elsewhere: a unit, a
//! city, a tile, a BLDG record) and its place in it. record.rs reads it.
//!
//! An input's record is how many calls had it null, a pointer (an address of the
//! game's memory or image) or another value, the least and greatest of those
//! others, up to 16 of them, and what the pointers pointed to, of the last
//! walk's objects (`units[]+0x0`). A field's is its type, size, place, how many
//! times the walks saw it, and its least and greatest value (or how often a
//! pointer was null). Nothing of the game's files is in it: only the values the
//! sessions' states held.
//!
//! The check (`check`, at the end of each state of make_args) reads what the
//! state writes, after the image's globals, and finds the values outside the
//! record:
//! - each argument and global of the function (overrides.toml's args and
//!   globals): null where the games never had it null, a pointer where they
//!   never passed one, or another value outside their least and greatest;
//! - for a pointer argument that the games passed to one kind of object (a unit,
//!   at one offset), the fields of the object that the state writes, as that
//!   object's;
//! - the fields of the game's static objects that the state writes (the game
//!   object, the scenario with its map, the players, the lists by id, the trade
//!   network), and of the objects they lead to through the lists by id (units,
//!   cities, citizens), the map's tiles and the arrays their pointers point to.
//!
//! A field or input that the record has nothing of (a function no session calls,
//! a field no walk reached) is not checked. A field of a scenario's record (a
//! GOVT record's, `scenario.governments[]`) also passes inside what the
//! install's own scenario files hold of it (real_biq): the game that loads one
//! holds those values, which the sessions, all of the default rules, never had.
//!
//! A value outside the record that the game reaches all the same is an edge
//! case, which a mark of tools/tester/data/reached.toml gives with its evidence:
//! one of an input that make_args applies, or one that the generator that makes
//! the value names with `reached` (README, "Reachable states"); the check passes
//! it.
//!
//! The check is part of every run of the overrides suite: it fails the tests
//! whose states have a value outside the record that neither a limit nor a
//! `reached` mark allows.

use std::cmp::Reverse;
use std::collections::{BinaryHeap, HashMap, HashSet};
use std::hash::{BuildHasherDefault, Hasher};
use std::sync::OnceLock;

use civ3_gen::args::{Kind, Val, Where as ArgWhere};
use civ3_gen::harness::{self, game_place, ABS_SIZE, IMAGE_BASE};
use civ3_gen::state::{Placed, State, Where, M32};
use civ3_gen::toml::{self, Value};
use civ3_gen::util::float_text;

use crate::memory::{Memory, Runs, Segments};
use crate::real_biq;
pub use crate::record::{Base, Field, Function, Input, Num, RawRecord, Values};

/// The stack dwords that the record has of each call (value_hash.cpp's
/// stack_args).
pub const STACK_ARGS: usize = 12;

// The bases that the walk reaches otherwise than through a pointer field named
// as they are: the lists by id, by the list (a static object, or a field of the
// base's parent) whose slots hold their item bases, and the map's tiles, an
// array of pointers to them.
const ID_LISTS: [(&str, Option<&str>, Option<&str>); 3] = [
    ("units[]", Some("unit_list"), None),
    ("cities[]", Some("city_list"), None),
    ("cities[].citizen_objects[]", None, Some("citizens")),
];
const POINTER_ARRAYS: [(&str, &str, &str); 1] = [("scenario.map.tiles[]", "map.tiles", "map.tile_count")];

// The arrays that a pointer field points to whose element count is a field of
// the game's: by the array's base, the base that holds the count (None for the
// array's parent), the count's field, and the elements per count (the views'
// comments: civ3/include/civ3/game/scenario.h, game.h, player.h). The check
// reads no element past it where the state writes the count, as the bytes after
// an array are the layout's next object's.
const SCENARIO_ARRAYS: [(&str, &str); 23] = [
    ("buildings", "building_count"), ("cities", "city_count"), ("citizens", "citizen_count"),
    ("civilizations", "civilization_count"), ("colonies", "colony_count"), ("cultures", "culture_count"),
    ("difficulties", "difficulty_count"), ("eras", "era_count"), ("espionage", "espionage_count"),
    ("experience", "experience_count"), ("governments", "government_count"), ("leaders", "leader_count"),
    ("resources", "resource_count"), ("start_locations", "start_location_count"), ("techs", "tech_count"),
    ("terrains", "terrain_count"), ("unit_types", "unit_type_count"), ("units", "unit_count"),
    ("worker_jobs", "worker_job_count"), ("world_sizes", "world_size_count"),
    ("game_setup.playable_civs", "game_setup.playable_civ_count"),
    ("rules.spaceship_parts", "rules.spaceship_part_count"),
    ("rules.culture_level_names", "rules.culture_level_count"),
];
// The globals that hold a copy of the scenario's count of a section's records
// (the loader sets both), by the scenario's field.
const SCENARIO_COUNT_GLOBALS: [(&str, &str); 7] = [
    ("scenario_good_count", "resource_count"), ("scenario_building_count", "building_count"),
    ("scenario_civilization_count", "civilization_count"), ("scenario_government_count", "government_count"),
    ("scenario_tech_count", "tech_count"), ("scenario_unit_type_count", "unit_type_count"),
    ("scenario_worker_job_count", "worker_job_count"),
];

fn array_counts() -> HashMap<String, (Option<&'static str>, String, i64)> {
    let mut out = HashMap::new();
    let mut add = |key: String, holder: Option<&'static str>, field: &str, per: i64| {
        out.insert(key, (holder, field.to_owned(), per));
    };
    for (a, c) in SCENARIO_ARRAYS {
        add(format!("scenario.{a}[]"), None, c, 1);
    }
    for a in ["per_tech_1", "tech_kinds"] {
        add(format!("game.{a}[]"), Some("scenario"), "tech_count", 1);
    }
    for a in ["unit_type_kinds", "unit_type_kinds_often"] {
        add(format!("game.{a}[]"), Some("scenario"), "unit_type_count", 1);
    }
    for a in ["wonder_cities", "wonders_built", "building_kinds", "building_kinds_often"] {
        add(format!("game.{a}[]"), Some("scenario"), "building_count", 1);
    }
    add("game.per_continent[]".into(), None, "continent_count", 1);
    for a in ["building_counts", "improvements_ordered", "improvement_weights", "small_wonder_cities", "small_wonders_announced"] {
        add(format!("players[].{a}[]"), Some("scenario"), "building_count", 1);
    }
    for a in ["unit_type_counts", "units_ordered", "unit_weights"] {
        add(format!("players[].{a}[]"), Some("scenario"), "unit_type_count", 1);
    }
    add("players[].spaceship_parts[]".into(), Some("scenario"), "rules.spaceship_part_count", 1);
    for a in ["unknown_1600", "unknown_1604", "unknown_1608", "unknown_160c", "cities_on_landmass"] {
        add(format!("players[].{a}[]"), None, "landmass_count", 1);
    }
    add("players[].unknown_1614[]".into(), Some("scenario"), "resource_count", 32 * 3);
    add("players[].spare_resources[]".into(), Some("scenario"), "resource_count", 1);
    add("scenario.cities[].buildings[]".into(), None, "building_count", 1);
    add("scenario.civilizations[].city_names[]".into(), None, "city_name_count", 1);
    add("scenario.civilizations[].military_leaders[]".into(), None, "military_leader_count", 1);
    add("scenario.civilizations[].scientific_leaders[]".into(), None, "scientific_leader_count", 1);
    add("scenario.governments[].relations[]".into(), None, "relation_count", 1);
    add("scenario.leaders[].start_techs[]".into(), None, "start_tech_count", 1);
    add("scenario.leaders[].start_units[]".into(), None, "start_unit_count", 1);
    add("replay.turns[]".into(), None, "turn_count", 1);
    add("replay.turns[].entries[]".into(), None, "entry_count", 1);
    add("cities[].timers[]".into(), None, "timer_count", 1);
    add("cities[].buildings.entries[]".into(), None, "buildings.count", 1);
    // A list's slots, as many as its capacity (id_list.h).
    add("cities[].citizens.slots[]".into(), None, "citizens.capacity", 1);
    add("city_list.slots[]".into(), None, "capacity", 1);
    add("unit_list.slots[]".into(), None, "capacity", 1);
    add("tile_units.slots[]".into(), None, "capacity", 1);
    add("units[].escorters.ids[]".into(), None, "escorters.count", 1);
    out
}

// id_list.h: a list's slots and last, a slot's size and item, and the item base
// in each object.
const LIST_SLOTS: i64 = 0x04;
const LIST_LAST: i64 = 0x10;
const SLOT_SIZE: i64 = 8;
const SLOT_ITEM: i64 = 4;
const ITEM_BASE: i64 = 0x1C;
/// The most elements of an array that the check follows.
pub const MOST_ELEMENTS: i64 = 4096;

// The bases of the scenario's arrays of records that the install's scenario
// files have (real_biq's decoders), by their section.
const SCENARIO_RECORDS: [(&str, &str); 20] = [
    ("scenario.buildings[]", "BLDG"), ("scenario.citizens[]", "CTZN"), ("scenario.cultures[]", "CULT"),
    ("scenario.difficulties[]", "DIFF"), ("scenario.eras[]", "ERAS"), ("scenario.espionage[]", "ESPN"),
    ("scenario.experience[]", "EXPR"), ("scenario.resources[]", "GOOD"), ("scenario.techs[]", "TECH"),
    ("scenario.worker_jobs[]", "TFRM"), ("scenario.world_sizes[]", "WSIZ"), ("scenario.governments[]", "GOVT"),
    ("scenario.leaders[]", "LEAD"), ("scenario.unit_types[]", "PRTO"), ("scenario.civilizations[]", "RACE"),
    ("scenario.terrains[]", "TERR"), ("scenario.cities[]", "CITY"), ("scenario.units[]", "UNIT"),
    ("scenario.colonies[]", "CLNY"), ("scenario.start_locations[]", "SLOC"),
];

const REPO: &str = concat!(env!("CARGO_MANIFEST_DIR"), "/../../../..");

/// Where the record is.
pub fn data_path() -> String {
    format!("{REPO}/tools/tester/data/ranges.bin")
}

/// The names of the record's functions and globals, which it keys by address: the
/// checkout's overrides.toml's.
pub fn keys() -> civ3_recomp::keys::Keys {
    civ3_recomp::keys::Keys::load(std::path::Path::new(REPO)).unwrap_or_else(|e| panic!("{}", e.0))
}

/// The hand-written functions of the C runtime (civ3/crt/), by their
/// overrides.toml names.
pub fn crt_functions() -> &'static HashSet<String> {
    static CRT: OnceLock<HashSet<String>> = OnceLock::new();
    CRT.get_or_init(|| {
        let mut out = HashSet::new();
        let dir = format!("{REPO}/civ3/crt");
        for entry in std::fs::read_dir(&dir).unwrap_or_else(|e| panic!("{dir}: {e}")) {
            let path = entry.expect("an entry of civ3/crt").path();
            if path.extension().is_some_and(|x| x == "cpp") {
                let text = std::fs::read(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
                crt_names(&text, &mut out);
            }
        }
        out
    })
}

// `CIV3_(?!RECOMPILED)[A-Z_]+\(\s*([A-Za-z_0-9]+)`, every match.
fn crt_names(text: &[u8], out: &mut HashSet<String>) {
    let mut at = 0;
    while let Some(p) = text[at..].windows(5).position(|w| w == b"CIV3_") {
        let start = at + p;
        at = start + 1;
        let mut k = start + 5;
        if text[k..].starts_with(b"RECOMPILED") {
            continue;
        }
        let word = k;
        while text.get(k).is_some_and(|c| c.is_ascii_uppercase() || *c == b'_') {
            k += 1;
        }
        if k == word || text.get(k) != Some(&b'(') {
            continue;
        }
        k += 1;
        while text.get(k).is_some_and(u8::is_ascii_whitespace) {
            k += 1;
        }
        let name = k;
        while text.get(k).is_some_and(|c| c.is_ascii_alphanumeric() || *c == b'_') {
            k += 1;
        }
        if k > name {
            out.insert(String::from_utf8(text[name..k].to_vec()).expect("ASCII"));
            at = k;
        }
    }
}

/// One of the game's own limits of a field (data/limits.toml), by the check's
/// label, with its reason. A limit is exactly one of a range (with `even`), a
/// mask of the game's bits or the values the game sets.
#[derive(Clone, Debug)]
pub struct Limit {
    pub lo: Option<i64>,
    pub hi: Option<i64>,
    pub even: bool,
    pub mask: Option<i64>,
    pub values: Option<Vec<i64>>,
    pub why: String,
}

/// The game's own limits (data/limits.toml), by the check's label; a limit that
/// isn't one of the shapes is the file's error and panics.
pub fn limits() -> &'static HashMap<String, Limit> {
    static LIMITS: OnceLock<HashMap<String, Limit>> = OnceLock::new();
    LIMITS.get_or_init(|| {
        let path = format!("{REPO}/tools/tester/data/limits.toml");
        let text = std::fs::read_to_string(&path).unwrap_or_else(|e| panic!("{path}: {e}"));
        let mut out = HashMap::new();
        for (key, e) in toml::parse(&text).items {
            let refused = || -> ! {
                panic!("{path}: [{key}] needs lo <= hi, a mask of the game's bits or the values the game sets, and its why, with its evidence if it has any, and nothing else")
            };
            let Value::Table(t) = e else { refused() };
            if t.items.iter().any(|(k, _)| !["lo", "hi", "even", "mask", "values", "why", "evidence"].contains(&k.as_str())) {
                refused();
            }
            let int = |k: &str| {
                t.get(k).map(|v| v.as_int().unwrap_or_else(|| panic!("{path}: [{key}] {k} is no integer")))
            };
            let (lo, hi, mask) = (int("lo"), int("hi"), int("mask"));
            let why = t.get("why").and_then(Value::as_str).unwrap_or("").to_owned();
            let values = t.get("values").map(|v| {
                let list = v.as_array().unwrap_or_else(|| panic!("{path}: [{key}] values is no array"));
                list.iter().map(|x| x.as_int().unwrap_or_else(|| panic!("{path}: [{key}] a value is no integer"))).collect()
            });
            let even = t.get("even").is_some_and(|v| v.as_bool().unwrap_or_else(|| panic!("{path}: [{key}] even")));
            let kinds = mask.is_some() as u8 + values.is_some() as u8 + lo.is_some() as u8;
            let ranged = lo.is_some() || hi.is_some() || t.get("even").is_some();
            if why.is_empty()
                || kinds != 1
                || lo.is_some_and(|l| !hi.is_some_and(|h| l <= h))
                || lo.is_none() && ranged
            {
                refused();
            }
            out.insert(key, Limit { lo, hi, even, mask, values, why });
        }
        out
    })
}

/// The bits the game defines of the flag word of `label` (a mask of
/// data/limits.toml), which the generators set only of.
pub fn bits(label: &str) -> i64 {
    limits()
        .get(label)
        .and_then(|l| l.mask)
        .unwrap_or_else(|| panic!("no mask of {label} in limits.toml"))
}

/// The size each of `inputs`' values is recorded at (civ3/state/value_hash.cpp's
/// ranges_call, which takes `recomp ranges probes`' sizes): a global's own size up to
/// a dword, where its name has no offset, and a dword for the others, the registers'
/// and the stack's. `size` gives a global's declared size, by its name.
pub fn input_sizes(args: usize, globals: &[&str], thread: usize, world: usize, size: impl Fn(&str) -> Option<i64>) -> Vec<u32> {
    let mut out = vec![4; args];
    out.extend(globals.iter().map(|g| if g.contains('+') { 4 } else { size(g).unwrap_or(4).clamp(1, 4) as u32 }));
    out.extend((0..thread + world).map(|_| 4));
    out
}

/// The record's names of an override's args, globals, thread fields and worlds
/// (parse_args' order): eax, ecx or edx, s<n> for the n-th stack dword,
/// g:<global> (overrides.toml's key), and None for what the record has not (the
/// x87's, a 64-bit pair, the thread's, a world's). `args` are overrides.toml's
/// texts, `globals` the globals' keys.
pub fn inputs(args: &[&str], globals: &[&str], thread: usize, world: usize) -> Vec<Option<String>> {
    let mut out = Vec::with_capacity(args.len() + globals.len() + thread + world);
    let mut slot = 0;
    for a in args {
        // str.rpartition: no "=" leaves it all the kind.
        let (reg, kind) = a.rsplit_once('=').unwrap_or(("", a));
        if !reg.is_empty() {
            out.push(["eax", "ecx", "edx"].contains(&reg).then(|| reg.to_owned()));
            continue;
        }
        let wide = kind.split(':').next() == Some("double");
        out.push((!wide && slot < STACK_ARGS).then(|| format!("s{slot}")));
        slot += if wide { 2 } else { 1 };
    }
    out.extend(globals.iter().map(|g| Some(format!("g:{g}"))));
    out.extend((0..thread + world).map(|_| None));
    out
}

const TESTER: [(i64, i64); 8] = [
    (harness::DATA, harness::DATA + harness::DATA_SIZE),
    (harness::ABS, harness::ABS + harness::ABS_SIZE),
    (harness::JGL, harness::JGL + harness::JGL_SIZE),
    (harness::OUT, harness::OUT + harness::OUT_SIZE),
    (harness::BIG, harness::BIG + harness::BIG_SIZE),
    (harness::DEEP_STACK, harness::DEEP_STACK + harness::DEEP_STACK_SIZE),
    (harness::STACK, harness::STACK + harness::STACK_SIZE),
    (harness::CODE_BASE, harness::CODE_BASE + 0x1000000),
];

/// Whether v is an address of the tester's memory: what it gives for a pointer.
#[inline]
pub fn tester_pointer(v: i64) -> bool {
    if !(harness::DATA..harness::CODE_BASE + 0x1000000).contains(&v) {
        return false;
    }
    TESTER.iter().any(|(lo, hi)| *lo <= v && v < *hi)
}

/// `v`'s low `size` bytes as a signed number.
#[inline]
pub fn signed(v: i64, size: u32) -> i64 {
    let bits = 8 * size;
    let v = v & ((1i64 << bits) - 1);
    if v >> (bits - 1) != 0 { v - (1i64 << bits) } else { v }
}

const SUPPORTED: u16 = 1;
const POINTER: u16 = 2;
const SIGNED: u16 = 4;
const KNOWN: u16 = 8;
const ADDRESSES: u16 = 16;
const ZERO: u16 = 32;
const ALL_NULL: u16 = 64;
const EVEN: u16 = 128;
const LIMITED: u16 = 256;
const MASKED: u16 = 512;
const SCENARIO: u16 = 1024;

/// A field's fast path of passing values (FieldCheck) and what its findings
/// read; findings still use `field_finding`, including every case this path
/// does not handle. One for each field of a base, shared by the places a base's
/// flat table has it at.
#[derive(Clone, Copy)]
struct FastRule {
    flags: u16,
    size: u8,
    mask: u32,
    lo: i64,
    hi: i64,
    limit_lo: i64,
    limit_hi: i64,
    scenario_lo: i64,
    scenario_hi: i64,
}

struct Rule {
    fast: FastRule,
    field: u32,
    limit: Option<&'static Limit>,
    scenario: Option<(i64, i64)>,
    label: String,
}

impl std::ops::Deref for Rule {
    type Target = FastRule;
    fn deref(&self) -> &FastRule { &self.fast }
}

impl FastRule {
    /// FieldCheck.passes of a supported field: with its bytes, or None where one
    /// is unset.
    #[inline]
    fn passes(&self, word: Option<u32>) -> bool {
        let flags = self.flags;
        let Some(raw) = word else { return true };
        let mut value = raw as i64;
        if flags & SIGNED != 0 && value & (1i64 << (8 * self.size - 1)) != 0 {
            value -= 1i64 << (8 * self.size);
        }
        if flags & POINTER != 0 {
            return if raw == 0 { flags & ZERO != 0 } else { flags & ALL_NULL == 0 && tester_pointer(raw as i64) };
        }
        if self.size == 4 && raw != 0 && tester_pointer(raw as i64) {
            return flags & ADDRESSES != 0 || flags & KNOWN != 0 && self.lo <= value && value <= self.hi;
        }
        if flags & KNOWN == 0 || flags & EVEN != 0 && value % 2 != 0 {
            return false;
        }
        self.lo <= value && value <= self.hi
            || flags & MASKED != 0 && raw & !self.mask == 0
            || flags & LIMITED != 0 && self.limit_lo <= value && value <= self.limit_hi
            || flags & SCENARIO != 0 && self.scenario_lo <= value && value <= self.scenario_hi
    }
}

// A base's fields laid out for the check by offset, those of the elements in
// place with their own indices, and those of the bases in place in it (players[]
// in players).
#[derive(Default, Clone)]
struct Flat {
    offs: Vec<i64>,
    slots: Vec<u32>,
    size: i64,
}

// How a base's objects are found.
enum Walk {
    Nothing,
    Static(i64),
    Elements { parent: u32, offsets: Vec<i64>, lo: i64, hi: i64, size: i64 },
    StaticList(i64),
    FieldList { parent: u32, slots: i64 },
    Tiles { parent: u32, tiles: Option<i64>, count: Option<i64> },
    Pointed { parent: u32, field: i64, size: i64, count: Option<Count> },
}

// array_count's: None for the array's parent.
struct Count {
    holder: Option<u32>,
    offset: i64,
    size: usize,
    signed: bool,
    per: i64,
}

struct Tables {
    rules: Vec<Rule>,
    // The common passing path does not load labels, limits or finding metadata.
    fast: Vec<FastRule>,
    flat: Vec<Flat>,
    walks: Vec<Walk>,
    // The bases whose objects the check goes through, in their order.
    walked: Vec<u32>,
    // Those that are the parent of another, whose elements' spans its walk reads.
    parents: Vec<bool>,
    scenario: HashMap<String, (i64, i64)>,
}

/// The record, with its derived tables made at first use, once, for all tests.
pub struct Record {
    pub raw: RawRecord,
    tables: OnceLock<Tables>,
}

impl Record {
    pub fn parse(data: &[u8], keys: &civ3_recomp::keys::Keys) -> Record {
        Record { raw: RawRecord::parse(data, keys), tables: OnceLock::new() }
    }

    fn tables(&self) -> &Tables {
        self.tables.get_or_init(|| Tables::new(&self.raw))
    }

    /// `scenario_limits`: the least and greatest value of each integer field of
    /// the scenario's records among the install's scenario files, and of the
    /// scenario's count of each, by the check's label; none where real_biq has
    /// not read them.
    pub fn scenario_limit(&self, label: &str) -> Option<(i64, i64)> {
        self.tables().scenario.get(label).copied()
    }

    pub fn scenario_limit_count(&self) -> usize {
        self.tables().scenario.len()
    }
}

fn product(dims: &[(i64, i64)], base: i64, out: &mut Vec<i64>) {
    match dims.split_first() {
        None => out.push(base),
        Some(((stride, count), rest)) => {
            for i in 0..*count {
                product(rest, base + i * stride, out);
            }
        }
    }
}

fn scenario_limits(rec: &RawRecord) -> HashMap<String, (i64, i64)> {
    let mut out = HashMap::new();
    let range = |vals: &mut dyn Iterator<Item = i64>| {
        vals.fold(None, |m: Option<(i64, i64)>, v| Some(m.map_or((v, v), |(a, b)| (a.min(v), b.max(v)))))
    };
    for (key, tag) in SCENARIO_RECORDS {
        let Some(id) = rec.base_id(key) else { continue };
        for f in rec.fields_of(&rec.bases[id]) {
            if f.kind != b'i' && f.kind != b'u' {
                continue;
            }
            let mut offs = Vec::new();
            product(rec.dims_of(f.dims), f.offset, &mut offs);
            let mut vals = offs
                .iter()
                .flat_map(|o| real_biq::field_values(tag, *o as usize, f.size as usize, f.kind == b'i'))
                .copied();
            if let Some(r) = range(&mut vals) {
                out.insert(format!("{key}|{}", rec.str(f.name)), r);
            }
        }
    }
    // And the arrays those records point to.
    for key in real_biq::NESTED {
        let Some(id) = rec.base_id(key) else { continue };
        for f in rec.fields_of(&rec.bases[id]) {
            if (f.kind == b'i' || f.kind == b'u') && f.dims.0 == f.dims.1 {
                let vals = real_biq::nested_values(key, f.offset as usize, f.size as usize, f.kind == b'i');
                if let Some(r) = range(&mut vals.iter().copied()) {
                    out.insert(format!("{key}|{}", rec.str(f.name)), r);
                }
            }
        }
    }
    // And the scenario's counts of them, each file's.
    for (array, count) in SCENARIO_ARRAYS {
        let key = format!("scenario.{array}[]");
        let tag = SCENARIO_RECORDS.iter().find(|(k, _)| *k == key).map_or("", |(_, t)| *t);
        if let Some(r) = range(&mut real_biq::counts(tag).iter().copied()) {
            out.insert(format!("scenario|{count}"), r);
        }
    }
    for (g, count) in SCENARIO_COUNT_GLOBALS {
        if let Some(r) = out.get(&format!("scenario|{count}")).copied() {
            out.insert(format!("g:{g}"), r);
        }
    }
    out
}

impl Tables {
    fn new(rec: &RawRecord) -> Tables {
        let scenario = scenario_limits(rec);
        let mut rules = Vec::new();
        let mut children: Vec<Vec<u32>> = vec![Vec::new(); rec.bases.len()];
        let mut parents = vec![false; rec.bases.len()];
        for (id, b) in rec.bases.iter().enumerate() {
            if (b.kind == b'e' || b.kind == b'h') && !rec.str(b.parent).is_empty() {
                // Any parent's name takes children; those without a base are
                // never looked up.
                if let Some(p) = rec.base_id(rec.str(b.parent)) {
                    children[p].push(id as u32);
                    parents[p] = true;
                }
            }
        }
        let lims = limits();
        let mut own_rows: Vec<Vec<(i64, u32)>> = Vec::with_capacity(rec.bases.len());
        for b in &rec.bases {
            let key = rec.str(b.name);
            let mut row = Vec::new();
            for (k, f) in rec.fields_of(b).iter().enumerate() {
                if f.n == 0 && f.addresses.unwrap_or(0) == 0 {
                    continue;
                }
                let label = format!("{key}|{}", rec.str(f.name));
                let slot = rules.len() as u32;
                let field = b.fields.0 + k as u32;
                rules.push(make_rule(f, field, &label, lims.get(&label), scenario.get(&label).copied()));
                let mut offs = Vec::new();
                product(rec.dims_of(f.dims), f.offset, &mut offs);
                row.extend(offs.into_iter().map(|o| (o, slot)));
            }
            own_rows.push(row);
        }
        let mut memo: Vec<Option<Vec<(i64, u32)>>> = vec![None; rec.bases.len()];
        for id in 0..rec.bases.len() {
            flatten(rec, id, &children, &own_rows, &mut memo);
        }
        let flat = memo
            .into_iter()
            .enumerate()
            .map(|(id, row)| {
                let row = row.expect("made above");
                Flat {
                    offs: row.iter().map(|e| e.0).collect(),
                    slots: row.iter().map(|e| e.1).collect(),
                    size: rec.bases[id].size,
                }
            })
            .collect();
        let counts = array_counts();
        let walks = (0..rec.bases.len()).map(|id| make_walk(rec, id, &counts)).collect();
        let walked = (0..rec.bases.len() as u32).filter(|id| rec.bases[*id as usize].kind != b'e').collect();
        let fast = rules.iter().map(|r| r.fast).collect();
        Tables { rules, fast, flat, walks, walked, parents, scenario }
    }
}

fn make_rule(f: &Field, field: u32, label: &str, limit: Option<&'static Limit>, scenario: Option<(i64, i64)>) -> Rule {
    let kind = f.kind;
    let supported = matches!(kind, b'i' | b'u' | b'p') && matches!(f.size, 1 | 2 | 4);
    assert!(
        supported && (kind != b'p' || f.size == 4) || kind == b'f' && matches!(f.size, 4 | 8),
        "{label}: a field of type {} and size {}",
        kind as char,
        f.size
    );
    let mut flags = 0;
    let mut set = |on: bool, flag: u16| {
        if on {
            flags |= flag;
        }
    };
    set(supported, SUPPORTED);
    set(kind == b'p', POINTER);
    set(kind == b'i', SIGNED);
    set(f.n != 0, KNOWN);
    set(f.addresses.unwrap_or(0) != 0, ADDRESSES);
    set(f.nulls.unwrap_or(0) != 0, ZERO);
    set(f.nulls == Some(f.n), ALL_NULL);
    set(limit.is_some_and(|l| l.even), EVEN);
    set(limit.is_some_and(|l| l.lo.is_some()), LIMITED);
    set(limit.is_some_and(|l| l.mask.is_some()), MASKED);
    set(scenario.is_some(), SCENARIO);
    let int = |n: Option<Num>| if supported { n.map_or(0, Num::as_int) } else { 0 };
    let (limit_lo, limit_hi) = limit.and_then(|l| l.lo.zip(l.hi)).unwrap_or((0, 0));
    let (scenario_lo, scenario_hi) = scenario.unwrap_or((0, 0));
    Rule {
        fast: FastRule {
        flags,
        size: f.size as u8,
        mask: limit.and_then(|l| l.mask).map_or(0, |m| (m & M32) as u32),
        lo: int(f.lo),
        hi: int(f.hi),
        limit_lo,
        limit_hi,
        scenario_lo,
        scenario_hi,
        },
        field,
        limit,
        scenario,
        label: label.to_owned(),
    }
}

fn flatten(
    rec: &RawRecord,
    id: usize,
    children: &[Vec<u32>],
    own: &[Vec<(i64, u32)>],
    memo: &mut Vec<Option<Vec<(i64, u32)>>>,
) {
    if memo[id].is_some() {
        return;
    }
    let mut out = own[id].clone();
    for child in &children[id] {
        let c = &rec.bases[*child as usize];
        if c.kind != b'e' {
            continue;
        }
        flatten(rec, *child as usize, children, own, memo);
        let fields = memo[*child as usize].as_ref().expect("made above");
        let mut places = Vec::new();
        product(rec.dims_of(c.dims), c.offset, &mut places);
        for at in places {
            out.extend(fields.iter().map(|(o, slot)| (at + o, *slot)));
        }
    }
    // Stable: equal offsets keep their order.
    out.sort_by_key(|e| e.0);
    memo[id] = Some(out);
}

fn make_walk(rec: &RawRecord, id: usize, counts: &HashMap<String, (Option<&'static str>, String, i64)>) -> Walk {
    let b = &rec.bases[id];
    let key = rec.str(b.name);
    let parent = rec.base_id(rec.str(b.parent));
    match b.kind {
        b'r' => {
            if (IMAGE_BASE..IMAGE_BASE + ABS_SIZE).contains(&b.addr) {
                Walk::Static(game_place(b.addr))
            } else {
                Walk::Nothing
            }
        }
        b'e' => {
            let Some(parent) = parent else { return Walk::Nothing };
            let mut offsets = Vec::new();
            product(rec.dims_of(b.dims), b.offset, &mut offsets);
            let lo = offsets.iter().copied().min().unwrap_or(0);
            let hi = offsets.iter().copied().max().unwrap_or(0) + b.size;
            Walk::Elements { parent: parent as u32, offsets, lo, hi, size: b.size }
        }
        b'h' => {
            if let Some((_, list, field)) = ID_LISTS.iter().find(|(k, _, _)| *k == key) {
                if let Some(list) = list {
                    return match rec.base_id(list) {
                        Some(s) => Walk::StaticList(game_place(rec.bases[s].addr)),
                        None => Walk::Nothing,
                    };
                }
                let parent = parent.unwrap_or_else(|| panic!("{key}'s parent has no record"));
                let slots = format!("{}.slots", field.expect("a list's field"));
                return match rec.field_of(&rec.bases[parent], &slots) {
                    Some(f) => Walk::FieldList { parent: parent as u32, slots: f.offset },
                    None => Walk::Nothing,
                };
            }
            if let Some((_, ptr, count)) = POINTER_ARRAYS.iter().find(|(k, _, _)| *k == key) {
                let parent = parent.unwrap_or_else(|| panic!("{key}'s parent has no record"));
                let pb = &rec.bases[parent];
                return Walk::Tiles {
                    parent: parent as u32,
                    tiles: rec.field_of(pb, ptr).map(|f| f.offset),
                    count: rec.field_of(pb, count).map(|f| f.offset),
                };
            }
            // An array that a field of its parent points to, as far as the
            // state writes it.
            let Some(p) = parent.filter(|_| key.ends_with("[]")) else { return Walk::Nothing };
            let pb = &rec.bases[p];
            let name = &key[rec.str(b.parent).len() + 1..key.len() - 2];
            match rec.field_of(pb, name) {
                Some(pf) if pf.kind == b'p' && b.size != 0 => {
                    let count = counts.get(key).and_then(|(holder, field, per)| {
                        let (holder_id, holder_base) = match holder {
                            Some(h) => {
                                let at = rec.base_id(h)?;
                                (Some(at as u32), &rec.bases[at])
                            }
                            None => (None, pb),
                        };
                        let f = rec.field_of(holder_base, field)?;
                        Some(Count {
                            holder: holder_id,
                            offset: f.offset,
                            size: f.size as usize,
                            signed: f.kind == b'i',
                            per: *per,
                        })
                    });
                    Walk::Pointed { parent: p as u32, field: pf.offset, size: b.size, count }
                }
                _ => Walk::Nothing,
            }
        }
        other => panic!("{key} is a base of kind {}", other as char),
    }
}

/// The record, or None if there is none.
pub fn record() -> Option<&'static Record> {
    static RECORD: OnceLock<Option<Record>> = OnceLock::new();
    RECORD
        .get_or_init(|| std::fs::read(data_path()).ok().map(|data| Record::parse(&data, &keys())))
        .as_ref()
}

/// Loads the record and lays out its bases; real_biq::load first, whose values
/// the tables take in.
pub fn preload() {
    if let Some(rec) = record() {
        rec.tables();
    }
}

/// The tester's address of a field of a static object of the record `rec` (a
/// count of the scenario's that no global names), or None without a record.
pub fn static_field(rec: Option<&Record>, base: &str, field: &str) -> Option<i64> {
    let raw = &rec?.raw;
    let b = &raw.bases[raw.base_id(base)?];
    Some(game_place(b.addr) + raw.field_of(b, field)?.offset)
}

/// The values of the input `where_` (an input's record name) of the function
/// `name` that real games passed outside `values`, in the record `rec`: its
/// least and greatest, or the recorded values, of those outside; none without a
/// record. `size` is the input's (input_sizes), which the record holds it as a signed
/// number of. What a generator gives beyond a kind's usual values.
pub fn recorded_outside(rec: Option<&Record>, name: &str, where_: Option<&str>, size: u32, values: &[i64]) -> Vec<i64> {
    let (Some(rec), Some(where_)) = (rec, where_.filter(|w| !w.is_empty())) else { return Vec::new() };
    let raw = &rec.raw;
    let Some(r) = raw.function(name).and_then(|f| raw.input(f, where_)) else { return Vec::new() };
    if r.scalars == 0 {
        return Vec::new();
    }
    let outside = |v: &i64| !values.iter().any(|x| signed(*x, size) == *v);
    match raw.values_of(r.values).filter(|v| !v.is_empty()) {
        Some(list) => list.iter().copied().filter(outside).collect(),
        None => {
            let pair = [r.lo.expect("an input with scalars has a least"), r.hi.expect("and a greatest")];
            pair.into_iter().filter(outside).collect()
        }
    }
}

/// Marks a value of the state as an edge case the game reaches, by the name of
/// tools/tester/data/reached.toml's mark `placed:<name>`, which gives its reason
/// and evidence: at an address of the state, `size` bytes of it, or an input of
/// the function by its record's name (eax, ecx, edx, s<n> for the n-th stack
/// dword, g:<global>).
pub fn reached(st: &mut State, at: Where, mark: Placed, size: i64) {
    st.mark_reached(at, mark, size);
}

fn marked_input(st: &State, at: &str) -> bool {
    st.reached.iter().any(|(w, _, _)| matches!(w, Where::Name(n) if n == at))
}

fn marked_at(st: &State, at: i64, size: i64) -> bool {
    st.reached.iter().any(|(w, n, _)| matches!(w, Where::Address(a) if *a < at + size && at < *a + *n))
}

// The limit an input goes by: limits.toml's, or the scenario files' count.
#[derive(Clone, Copy)]
enum InputLimit {
    None,
    Table(&'static Limit),
    Span(i64, i64),
}

fn in_limit(limit: Option<&Limit>, v: i64) -> bool {
    let Some(limit) = limit else { return false };
    if let Some(mask) = limit.mask {
        return v & M32 & !mask == 0;
    }
    if let Some(values) = &limit.values {
        return values.contains(&v);
    }
    let (lo, hi) = (limit.lo.expect("a range"), limit.hi.expect("a range"));
    lo <= v && v <= hi && !(limit.even && v % 2 != 0)
}

// A float against a limit: a mask takes it truncated, values and bounds as it is.
fn float_in_limit(limit: Option<&Limit>, x: f64) -> bool {
    let Some(limit) = limit else { return false };
    if let Some(mask) = limit.mask {
        return (x.trunc() as i128 as i64) & M32 & !mask == 0;
    }
    if let Some(values) = &limit.values {
        return values.iter().any(|v| *v as f64 == x);
    }
    let (lo, hi) = (limit.lo.expect("a range") as f64, limit.hi.expect("a range") as f64);
    lo <= x && x <= hi && !(limit.even && x % 2.0 != 0.0)
}

fn input_in_limit(limit: InputLimit, v: i64) -> bool {
    match limit {
        InputLimit::None => false,
        InputLimit::Table(l) => in_limit(Some(l), v),
        InputLimit::Span(lo, hi) => lo <= v && v <= hi,
    }
}

fn limit_text(limit: &Limit) -> String {
    if let Some(values) = &limit.values {
        let list: Vec<String> = values.iter().map(i64::to_string).collect();
        return format!("the game's {}", list.join(","));
    }
    match limit.mask {
        Some(mask) => format!("the game's bits {mask:#x}"),
        None => format!("the game's {}..{}", limit.lo.expect("a range"), limit.hi.expect("a range")),
    }
}

// Why the value v of an input is outside its record and its limit
// (data/limits.toml: the input's, `g:<global>` or `<function>:<input>`, or
// `input:<input>`, or its kind's, `kind:<kind>`), or None.
fn input_finding(r: &Input, v: i64, size: u32, limit: InputLimit) -> Option<String> {
    // The record holds a value as a signed number of the input's size (input_sizes): a
    // byte's 0x80 as -128.
    let v = v & if size < 4 { (1i64 << (8 * size)) - 1 } else { M32 };
    let s = signed(v, size);
    if input_in_limit(limit, s) || v == 0 && r.nulls != 0 {
        return None;
    }
    let pointer = tester_pointer(v);
    if v != 0 && pointer && r.pointers != 0 {
        return None;
    }
    let range = (r.scalars != 0).then(|| {
        (r.lo.expect("an input with scalars has a least"), r.hi.expect("an input with scalars has a greatest"))
    });
    if range.is_some_and(|(lo, hi)| lo <= s && s <= hi) {
        return None;
    }
    if v == 0 {
        return Some("null, never in the games".to_owned());
    }
    Some(match (pointer, range) {
        (true, None) => "a pointer, never in the games".to_owned(),
        (true, Some((lo, hi))) => format!("a pointer, never in the games, whose other values are {lo}..{hi}"),
        (false, None) => {
            format!("{s}, where the games pass {}", if r.pointers != 0 { "pointers" } else { "only null" })
        }
        (false, Some((lo, hi))) => format!("{s}, outside {lo}..{hi}"),
    })
}

// Why the field at a is outside its record, its limit (data/limits.toml) and the
// scenario files' values of it (scenario_limits), or None. Pointers are strict:
// null where the games never had null, a number where they had pointers.
fn field_finding(st: &State, own: &Segments, a: i64, rule: &Rule, f: &Field) -> Option<String> {
    let size = rule.size as usize;
    let limit = rule.limit;
    if f.kind == b'f' {
        let mut b = [0; 8];
        if !own.read(st, a, &mut b[..size]) {
            return None;
        }
        let x = if size == 4 { f32::from_le_bytes([b[0], b[1], b[2], b[3]]) as f64 } else { f64::from_le_bytes(b) };
        if x.is_nan() {
            return (f.nans.unwrap_or(0) == 0).then(|| "NaN, never in the games".to_owned());
        }
        if f.n == 0 {
            return None;
        }
        let (lo, hi) = (f.lo.expect("a field seen has a least"), f.hi.expect("a field seen has a greatest"));
        if lo.as_f64() <= x && x <= hi.as_f64() || float_in_limit(limit, x) {
            return None;
        }
        return Some(format!("{}, outside {}..{}", float_text(x), lo.text(), hi.text()));
    }
    let raw = own.word(st, a, size)?;
    if f.kind == b'p' {
        let nulls = f.nulls.expect("a pointer's record counts its nulls");
        // Null where the games have none, unless the field's limit (limits.toml) allows 0: a
        // pointer that the code leaves null in a state the sessions never reach.
        if raw == 0 {
            return (nulls == 0 && !in_limit(limit, 0)).then(|| "null, never in the games".to_owned());
        }
        if nulls == f.n {
            return Some("not null, always null in the games".to_owned());
        }
        return (!tester_pointer(raw as i64)).then(|| "a number where the games have pointers".to_owned());
    }
    let v = if f.kind == b'i' { signed(raw as i64, size as u32) } else { raw as i64 };
    // A number that holds an address (a vtable's) is one of the tester's.
    if size == 4 && v != 0 && tester_pointer(v & M32) {
        if f.addresses.unwrap_or(0) != 0 || in_limit(limit, v) {
            return None;
        }
        if f.n == 0 {
            return Some("an address, never in the games".to_owned());
        }
        let (lo, hi) = (rule.lo, rule.hi);
        if !(lo <= v && v <= hi) {
            return Some(format!("an address, never in the games, whose values are {lo}..{hi}"));
        }
        return None;
    }
    if f.n == 0 {
        return Some(format!("{v}, where the games have addresses"));
    }
    if limit.is_some_and(|l| l.even) && v % 2 != 0 {
        return Some(format!("{v}, odd, where the game makes it even"));
    }
    let (lo, hi) = (rule.lo, rule.hi);
    if lo <= v && v <= hi || in_limit(limit, v) || rule.scenario.is_some_and(|(a, b)| a <= v && v <= b) {
        return None;
    }
    let mut why = format!("{v}, outside {lo}..{hi}");
    if let Some(limit) = limit {
        why.push_str(" and ");
        why.push_str(&limit_text(limit));
    }
    if let Some((a, b)) = rule.scenario {
        why.push_str(&format!(" and the scenarios' {a}..{b}"));
    }
    Some(why)
}

// The first of the sorted `offs` from `k` on that is not below `to`. A gap in a state's
// writes is mostly short: a binary search over all the fields left pays for the long ones.
#[inline]
fn skip_to(offs: &[i64], k: usize, to: i64) -> usize {
    let mut step = 1;
    let mut from = k;
    while from + step < offs.len() && offs[from + step] < to {
        from += step;
        step *= 2;
    }
    let end = (from + step).min(offs.len());
    from + offs[from..end].partition_point(|o| *o < to)
}

#[derive(Default)]
struct MulHash(u64);

impl Hasher for MulHash {
    fn finish(&self) -> u64 {
        self.0
    }
    fn write(&mut self, _: &[u8]) {
        unreachable!("keys hash as u64");
    }
    fn write_u64(&mut self, v: u64) {
        self.0 = v.wrapping_mul(0x9E3779B97F4A7C15);
    }
}

type Build = BuildHasherDefault<MulHash>;

// An object's key: its base and its address, which is under 2^40.
#[inline]
fn object_key(base: usize, at: i64) -> u64 {
    (base as u64) << 40 | (at as u64 & 0xFF_FFFF_FFFF)
}

#[derive(Clone, Copy)]
struct Part {
    lo: i64,
    hi: i64,
    owner: i64,
    has_owner: bool,
}

const NOT_WALKED: u32 = u32::MAX;

/// The check's buffers, which a thread's `Memory` keeps from state to state.
#[derive(Default)]
pub(crate) struct Scratch {
    own: Segments,
    runs: Runs,
    addrs: Vec<(u32, u32)>,
    found: Vec<i64>,
    checked: HashSet<u64, Build>,
    typed: HashMap<u64, (u32, u32), Build>,
    owned: HashMap<u64, (u32, u32), Build>,
    spans: Vec<(i64, i64)>,
    parts: Vec<Part>,
    record_parts: Vec<(i64, i64, i64)>,
    typed_spans: Vec<(i64, i64, i64)>,
    own_spans: Vec<(i64, i64)>,
    seen: Vec<bool>,
    seen_slots: Vec<u32>,
    out: Vec<(String, String)>,
    kinds: Vec<(i64, u32)>,
    kinds_built: bool,
    events: Vec<(i64, i64)>,
    points: Vec<(i64, i64)>,
    points_built: bool,
    active: BinaryHeap<Reverse<i64>>,
}

// Where an object's owned spans are.
#[derive(Clone, Copy)]
enum Spans {
    Store(u32, u32),
    Parts(usize, usize),
}

struct Check<'a> {
    st: &'a State,
    rec: &'a RawRecord,
    t: &'a Tables,
    used: &'a [(i64, i64)],
    s: &'a mut Scratch,
}

impl Check<'_> {
    // The innermost placement's end at each address, including overlaps. A world
    // can have thousands of placements and query each many times: its boundaries
    // are indexed once, at the first query, which most states' objects never
    // reach.
    fn end(&mut self, at: i64) -> i64 {
        let s = &mut *self.s;
        if !s.points_built {
            s.points_built = true;
            s.events.clear();
            s.points.clear();
            for (lo, hi) in self.used {
                s.events.push((*lo, *hi));
                s.events.push((*hi, 0));
            }
            s.events.sort_unstable();
            s.active.clear();
            let mut i = 0;
            while i < s.events.len() {
                let here = s.events[i].0;
                while i < s.events.len() && s.events[i].0 == here {
                    if s.events[i].1 > here {
                        s.active.push(Reverse(s.events[i].1));
                    }
                    i += 1;
                }
                while s.active.peek().is_some_and(|top| top.0 <= here) {
                    s.active.pop();
                }
                s.points.push((here, s.active.peek().map_or(M32 + 1, |top| top.0)));
            }
        }
        let k = s.points.partition_point(|p| p.0 <= at);
        if k == 0 { M32 + 1 } else { s.points[k - 1].1 }
    }

    // The object's own spans, else those of the record it is in.
    #[inline]
    fn spans_of(&self, base: usize, o: i64) -> Option<Spans> {
        let s = &*self.s;
        if !s.owned.is_empty() || !s.typed.is_empty() {
            let key = object_key(base, o);
            if let Some((a, b)) = s.owned.get(&key).or_else(|| s.typed.get(&key)) {
                return Some(Spans::Store(*a, *b));
            }
        }
        self.record_parts_of(o)
    }

    #[inline]
    fn record_parts_of(&self, o: i64) -> Option<Spans> {
        let parts = &self.s.record_parts;
        if parts.is_empty() {
            return None;
        }
        let a = parts.partition_point(|p| p.0 < o);
        let b = a + parts[a..].partition_point(|p| p.0 == o);
        (a != b).then_some(Spans::Parts(a, b))
    }

    #[inline]
    fn span(&self, spans: Spans, k: usize) -> Option<(i64, i64)> {
        match spans {
            Spans::Store(a, b) => (a as usize + k < b as usize).then(|| self.s.spans[a as usize + k]),
            Spans::Parts(a, b) => (a + k < b).then(|| {
                let p = self.s.record_parts[a + k];
                (p.1, p.2)
            }),
        }
    }

    // Walker.has.
    fn has(&mut self, base: usize, o: i64, off: i64) -> bool {
        match self.spans_of(base, o) {
            Some(spans) => {
                let at = o + off;
                let mut k = 0;
                while let Some((lo, hi)) = self.span(spans, k) {
                    if lo <= at && at + 4 <= hi {
                        return true;
                    }
                    k += 1;
                }
                false
            }
            None => o + off + 4 <= self.end(o),
        }
    }

    #[inline]
    fn u32_at(&self, a: i64) -> Option<i64> {
        self.s.own.word(self.st, a, 4).map(|v| v as i64)
    }

    #[inline]
    fn range_of(&self, id: usize) -> std::ops::Range<usize> {
        let (a, b) = self.s.addrs[id];
        a as usize..b as usize
    }

    // The tester's objects of the base that the state has, kept
    // in `found`. A base's walk needs its parent's, and it reads the count's
    // holder's: both walked first, as what they find depends on nothing else.
    fn walk(&mut self, id: usize) {
        if self.s.addrs[id].0 != NOT_WALKED {
            return;
        }
        // Empty while it is being walked.
        self.s.addrs[id] = (0, 0);
        let t = self.t;
        match &t.walks[id] {
            Walk::Elements { parent, .. } | Walk::FieldList { parent, .. } | Walk::Tiles { parent, .. } => {
                self.walk(*parent as usize)
            }
            Walk::Pointed { parent, count, .. } => {
                self.walk(*parent as usize);
                if let Some(Count { holder: Some(h), .. }) = count {
                    self.walk(*h as usize);
                }
            }
            Walk::Nothing | Walk::Static(_) | Walk::StaticList(_) => {}
        }
        let start = self.s.found.len() as u32;
        match &t.walks[id] {
            Walk::Nothing => {}
            Walk::Static(place) => self.s.found.push(*place),
            Walk::Elements { parent, offsets, lo, hi, size } => {
                self.walk_elements(id, *parent as usize, offsets, *lo, *hi, *size)
            }
            Walk::StaticList(list) => self.walk_list(*list),
            Walk::FieldList { parent, slots } => {
                let parent = *parent as usize;
                for k in self.range_of(parent) {
                    let o = self.s.found[k];
                    let list = o + slots - LIST_SLOTS;
                    if self.has(parent, o, slots - LIST_SLOTS + LIST_LAST) {
                        self.walk_list(list);
                    }
                }
            }
            Walk::Tiles { parent, tiles, count } => {
                let parent = *parent as usize;
                for k in self.range_of(parent) {
                    let o = self.s.found[k];
                    if let Some(off) = tiles {
                        if !self.has(parent, o, *off) {
                            continue;
                        }
                    }
                    let list = tiles.and_then(|off| self.u32_at(o + off));
                    let n = count.and_then(|off| self.u32_at(o + off));
                    if let (Some(list), Some(n)) = (list.filter(|t| *t != 0), n) {
                        for i in 0..n.min(MOST_ELEMENTS) {
                            if let Some(t) = self.u32_at(list + 4 * i).filter(|t| *t != 0) {
                                self.s.found.push(t);
                            }
                        }
                    }
                }
            }
            Walk::Pointed { parent, field, size, count } => {
                self.walk_pointed(id, *parent as usize, *field, *size, count.as_ref())
            }
        }
        self.s.addrs[id] = (start, self.s.found.len() as u32);
    }

    // Elements in place in their parent: those the state writes. Each parent is tested
    // on the elements' span (`lo`, `hi`), whatever spans its parts have.
    fn walk_elements(&mut self, id: usize, parent: usize, offsets: &[i64], lo: i64, hi: i64, size: i64) {
        let keep = self.t.parents[id];
        for k in self.range_of(parent) {
            let o = self.s.found[k];
            if !self.s.own.written(o + lo, hi - lo) {
                continue;
            }
            for off in offsets {
                let at = o + off;
                let spans_from = self.s.spans.len();
                if let Some(parts) = self.spans_of(parent, o) {
                    let mut j = 0;
                    while let Some((part_lo, part_hi)) = self.span(parts, j) {
                        if part_lo < at + size && at < part_hi {
                            self.s.spans.push((part_lo.max(at), part_hi.min(at + size)));
                        }
                        j += 1;
                    }
                } else {
                    let stop = (at + size).min(self.end(o));
                    if at < stop {
                        self.s.spans.push((at, stop));
                    }
                }
                let spans_to = self.s.spans.len();
                if spans_from == spans_to {
                    continue;
                }
                if keep {
                    self.s.owned.insert(object_key(id, at), (spans_from as u32, spans_to as u32));
                }
                let written = (spans_from..spans_to).any(|j| {
                    let (a, b) = self.s.spans[j];
                    self.s.own.written(a, b - a)
                });
                if !keep {
                    self.s.spans.truncate(spans_from);
                }
                if written {
                    self.s.found.push(at);
                }
            }
        }
    }

    fn walk_list(&mut self, list: i64) {
        let (Some(slots), Some(last)) = (self.u32_at(list + LIST_SLOTS), self.u32_at(list + LIST_LAST)) else {
            return;
        };
        if slots == 0 {
            return;
        }
        for i in 0..(signed(last, 4) + 1).min(MOST_ELEMENTS) {
            if let Some(item) = self.u32_at(slots + SLOT_SIZE * i + SLOT_ITEM).filter(|v| *v != 0) {
                self.s.found.push((item - ITEM_BASE) & M32);
            }
        }
    }

    fn walk_pointed(&mut self, id: usize, parent: usize, field: i64, size: i64, count: Option<&Count>) {
        for k in self.range_of(parent) {
            let o = self.s.found[k];
            if !self.has(parent, o, field) {
                continue;
            }
            let first = self.u32_at(o + field);
            let most = count.and_then(|c| self.array_count(c, o));
            let Some(first) = first.filter(|f| *f != 0) else { continue };
            let stop = if self.record_parts_of(first).is_none() && !self.is_owned(id, first) {
                Some(self.end(first))
            } else {
                None
            };
            for i in 0..most.map_or(MOST_ELEMENTS, |m| m.min(MOST_ELEMENTS)) {
                let at = first + i * size;
                if stop.is_some_and(|s| at >= s) {
                    break;
                }
                let n = stop.map_or(size, |s| size.min(s - at));
                if !self.s.own.written(at, n) {
                    break;
                }
                self.s.found.push(at);
            }
        }
    }

    // Whether the state owns it: a pointed array's is only ever typed.
    fn is_owned(&self, id: usize, at: i64) -> bool {
        !self.s.typed.is_empty() && self.s.typed.contains_key(&object_key(id, at))
    }

    // The elements of an array of the parent object at `parent_at`, where the
    // state writes its count, else None.
    fn array_count(&self, c: &Count, parent_at: i64) -> Option<i64> {
        let at = match c.holder {
            None => parent_at,
            Some(h) => self.s.found[self.range_of(h as usize)].first().copied()?,
        };
        let raw = self.s.own.word(self.st, at + c.offset, c.size)? as i64;
        let v = if c.signed { signed(raw, c.size as u32) } else { raw };
        Some(v.max(0) * c.per)
    }

    #[inline]
    fn in_out(&self, label: &str, flabel: &str) -> bool {
        self.s.out.iter().any(|(k, _)| {
            k.len() == label.len() + flabel.len() && k.starts_with(label) && k.ends_with(flabel)
        })
    }

    // The fields of the object of `base` at the tester's address `at` that the
    // state writes, but for those marked; with `start`, an address in it that a
    // pointer gives (a part of the object that the state places on its own, a map
    // in the scenario), those of the part from there to its placement's end.
    fn fields_of(&mut self, base: usize, at: i64, label: &str, start: Option<i64>) {
        let key = object_key(base, at);
        if !self.s.checked.insert(key) {
            return;
        }
        let t = self.t;
        let table = &t.flat[base];
        let full = table.size;
        let lo_at = start.unwrap_or(at);
        // A record of parts placed apart (State.parts) is those parts alone,
        // whatever lies between them; another ends with its placement.
        self.s.own_spans.clear();
        if let Some((a, b)) = self.s.typed.get(&key).copied() {
            let s = &mut *self.s;
            s.own_spans.extend_from_slice(&s.spans[a as usize..b as usize]);
        } else if !self.s.parts.is_empty() {
            let s = &mut *self.s;
            let k = s.parts.partition_point(|p| p.lo < at);
            for p in &s.parts[k..] {
                if p.lo >= at + full {
                    break;
                }
                if p.hi <= at + full && (!p.has_owner || p.owner == at) {
                    s.own_spans.push((p.lo, p.hi));
                }
            }
        }
        // The placements only shorten what is looked at: no need for them where
        // the whole is unwritten.
        if !self.s.own.written(lo_at, at + full - lo_at) {
            return;
        }
        let size = if self.s.own_spans.is_empty() { full.min(self.end(lo_at) - at) } else { full };
        let stop = at + size;
        if !self.s.own.written(lo_at, stop - lo_at) {
            return;
        }
        let (offs, slots) = (&table.offs[..], &table.slots[..]);
        let n = offs.len();
        let mut k = if lo_at == at { 0 } else { offs.partition_point(|o| *o < lo_at - at) };
        let mut run = self.s.runs.hi.partition_point(|h| *h <= lo_at);
        let unlabelled = label.is_empty();
        let st = self.st;
        let (mut seg_lo, mut seg_hi, mut seg_base, mut seg_data): (i64, i64, i64, &[u8]) = (0, 0, 0, &[]);
        // One pass over the sorted fields and the state's sorted runs: a gap in
        // the runs skips the fields in it.
        while k < n {
            let addr = at + offs[k];
            if addr >= stop {
                break;
            }
            let runs = &self.s.runs;
            while run < runs.hi.len() && runs.hi[run] <= addr {
                run += 1;
            }
            if run == runs.hi.len() {
                break;
            }
            let run_lo = runs.lo[run];
            if run_lo > addr {
                k = skip_to(offs, k, run_lo - at);
                continue;
            }
            let slot = slots[k] as usize;
            k += 1;
            if unlabelled && self.s.seen[slot] {
                continue;
            }
            let rule = &t.fast[slot];
            if rule.flags & SUPPORTED != 0 {
                // Fields mostly follow one another in a write: no search for
                // the next one's bytes.
                let n = rule.size as usize;
                if !(seg_lo <= addr && addr + n as i64 <= seg_hi) {
                    if let Some((hi, base, data)) = self.s.own.segment(st, addr) {
                        (seg_lo, seg_hi, seg_base, seg_data) = (addr, hi, base, data);
                    }
                }
                let word = if seg_lo <= addr && addr + n as i64 <= seg_hi {
                    let at = (addr - seg_base) as usize;
                    Some(match n {
                        4 => {
                            let b = &seg_data[at..at + 4];
                            u32::from_le_bytes([b[0], b[1], b[2], b[3]])
                        }
                        2 => u16::from_le_bytes([seg_data[at], seg_data[at + 1]]) as u32,
                        _ => seg_data[at] as u32,
                    })
                } else {
                    self.s.own.word(st, addr, n)
                };
                if rule.passes(word) {
                    continue;
                }
            }
            self.slow_field(addr, slot, label);
        }
    }

    #[cold]
    fn slow_field(&mut self, addr: i64, slot: usize, label: &str) {
        let rule = &self.t.rules[slot];
        if self.in_out(label, &rule.label) {
            return;
        }
        let n = rule.size as i64;
        if !self.s.own_spans.is_empty() && !self.s.own_spans.iter().any(|(lo, hi)| *lo <= addr && addr + n <= *hi) {
            return;
        }
        let f = &self.rec.fields[rule.field as usize];
        let Some(why) = field_finding(self.st, &self.s.own, addr, rule, f) else { return };
        if marked_at(self.st, addr, n) {
            return;
        }
        self.s.out.push((format!("{label}{}", rule.label), why));
        if label.is_empty() {
            self.s.seen[slot] = true;
            self.s.seen_slots.push(slot as u32);
        }
    }

    // Every object's kinds, for an argument's pointer: a strided record may own
    // only its late fields. Its nominal base is free for another allocation, so
    // it does not identify the kind of an unrelated pointer to those bytes.
    fn build_kinds(&mut self) {
        if self.s.kinds_built {
            return;
        }
        self.s.kinds_built = true;
        self.s.kinds.clear();
        for id in 0..self.rec.bases.len() {
            self.walk(id);
            for k in self.range_of(id) {
                let at = self.s.found[k];
                if !self.s.typed.is_empty() {
                    if let Some((a, b)) = self.s.typed.get(&object_key(id, at)).copied() {
                        if self.s.spans[a as usize..b as usize].iter().any(|(lo, hi)| *lo <= at && at < *hi) {
                            self.s.kinds.push((at, id as u32));
                        }
                        continue;
                    }
                }
                if let Some(parts) = self.record_parts_of(at) {
                    let mut anchored = false;
                    let mut j = 0;
                    while let Some((lo, hi)) = self.span(parts, j) {
                        anchored |= lo <= at && at < hi;
                        j += 1;
                    }
                    if !anchored {
                        continue;
                    }
                }
                self.s.kinds.push((at, id as u32));
            }
        }
        self.s.kinds.sort_unstable();
        self.s.kinds.dedup();
    }

    #[inline]
    fn has_kind(&self, at: i64, base: u32) -> bool {
        self.s.kinds.binary_search(&(at, base)).is_ok()
    }

    // The least by name of the kinds of the object at `at`.
    fn first_kind_at(&self, at: i64) -> Option<&str> {
        let a = self.s.kinds.partition_point(|k| k.0 < at);
        self.s.kinds[a..]
            .iter()
            .take_while(|k| k.0 == at)
            .map(|k| self.rec.str(self.rec.bases[k.1 as usize].name))
            .min()
    }
}

// An argument the check looks at, with what its record and limits say,
// resolved once for a test.
struct PlanInput {
    // Its place in `vals`.
    j: usize,
    // The size the record holds its values at (input_sizes).
    size: u32,
    where_: String,
    // `<where> <kind's text>`: the finding's name.
    label: String,
    // `<where>->`: the prefix of its object's fields.
    arrow: String,
    record: u32,
    limit: InputLimit,
    // (a base's id, offset) for each pointee; a base without a record never matches.
    places: Vec<(Option<u32>, i64)>,
    // The pointees' bases, sorted and joined.
    games: String,
    // The object a pointer points to, where the games' pointers all point to
    // one kind, at one offset, and none to memory of no walked object.
    top: Option<(Option<u32>, i64)>,
}

/// What `check` needs of a function's arguments, resolved once for a test.
pub struct Plan {
    rec: &'static Record,
    crt: bool,
    inputs: Vec<PlanInput>,
}

impl Plan {
    /// For the function `name`, whose args `args` (and globals) the record names
    /// `inputs` (each of `args`' record name, or None for one the record has
    /// not), recorded at `sizes` (input_sizes).
    pub fn new(rec: &'static Record, name: &str, inputs: &[Option<String>], sizes: &[u32], args: &[(ArgWhere, Kind)]) -> Plan {
        let raw = &rec.raw;
        let fs = raw.function(name);
        let lims = limits();
        let mut out = Vec::new();
        for (j, (where_, (_, k))) in inputs.iter().zip(args).enumerate() {
            let (Some(where_), Some(fs)) = (where_, fs) else { continue };
            if k.base == "double" {
                continue;
            }
            let Some(k_input) = raw.inputs_of(fs).iter().position(|r| raw.str(r.name) == where_) else { continue };
            let record = fs.inputs.0 as usize + k_input;
            let r = &raw.inputs[record];
            let is_global = where_.starts_with("g:");
            // (A global's copy of a scenario's count passes at the counts of
            // the install's scenario files, as the scenario's field does.)
            let named = if is_global { where_.clone() } else { format!("{name}:{where_}") };
            let limit = lims
                .get(&named)
                .or_else(|| lims.get(&format!("input:{where_}")))
                .or_else(|| lims.get(&format!("kind:{}", k.base)));
            let scen = if is_global { rec.scenario_limit(where_) } else { None };
            let limit = match (limit, scen) {
                (Some(l), _) => InputLimit::Table(l),
                (None, Some((lo, hi))) => InputLimit::Span(lo, hi),
                (None, None) => InputLimit::None,
            };
            // Keep legacy scalar/field observations, but never infer a type
            // from a recorder that could name a freed allocation (#357).
            let pointees = if r.pointee_source == 0 { &[][..] } else {
                r.pointees.map_or(&[][..], |(a, b)| &raw.pointees[a as usize..b as usize])
            };
            // str.rpartition("+") and int(off, 16): no "+" is an empty base.
            let place = |p: &(u32, u64)| {
                let text = raw.str(p.0);
                let (base, off) = text.rsplit_once('+').unwrap_or(("", text));
                let off = off.strip_prefix("0x").unwrap_or(off);
                let off = i64::from_str_radix(off, 16).unwrap_or_else(|_| panic!("the pointee {text}"));
                (base, off)
            };
            let places = pointees
                .iter()
                .map(|p| {
                    let (base, off) = place(p);
                    (raw.base_id(base).map(|b| b as u32), off)
                })
                .collect();
            let mut names: Vec<&str> = pointees.iter().map(|p| place(p).0).collect();
            names.sort_unstable();
            names.dedup();
            // The first of the greatest.
            let total: u64 = pointees.iter().map(|p| p.1).sum();
            let top = pointees.iter().fold(None, |m: Option<&(u32, u64)>, p| match m {
                Some(best) if best.1 >= p.1 => Some(best),
                _ => Some(p),
            });
            // Only where every call's pointer was in that object: a pointer into
            // none of the walks' objects (a caller's frame local, #353) is a kind
            // the record does not know, so the inputs' other calls do not say it.
            let top = top.filter(|p| p.1 == total && total == r.pointee_pointers).map(|p| {
                let (base, off) = place(p);
                (raw.base_id(base).map(|b| b as u32), off)
            });
            out.push(PlanInput {
                j,
                size: sizes.get(j).copied().unwrap_or(4),
                where_: where_.clone(),
                label: format!("{where_} {}", k.text),
                arrow: format!("{where_}->"),
                record: record as u32,
                limit,
                places,
                games: names.join(", "),
                top,
            });
        }
        Plan { rec, crt: crt_functions().contains(name), inputs: out }
    }
}

/// Puts in `st.ranges` the state's values outside the record of the function's
/// inputs (`plan`, with the state's `vals`) and of the game's objects, as
/// (input, why, edge), edge for the test's edge states, but for those `reached`
/// marks: the first of each input or field (of every player's, say), which is
/// what the report counts. Its writes from `start` on are the state's own, after
/// the image's globals. An object that starts in one of the layout's placements
/// (`used`) ends with it: a generator places a shorter one than the game's where
/// the code reads only its first fields, and what follows is another object's.
/// `mem` is as `invariants::settle` left it.
pub fn check(st: &mut State, plan: &Plan, vals: &[Val], start: usize, edge: bool, used: &[(i64, i64)], mem: &mut Memory) {
    let raw = &plan.rec.raw;
    let t = plan.rec.tables();
    mem.sync(st);
    let mut scratch = std::mem::take(&mut mem.ranges);
    mem.own_writes(start, &mut scratch.own, &mut scratch.runs);
    prepare(st, raw, &mut scratch);
    if scratch.seen.len() < t.rules.len() {
        scratch.seen.resize(t.rules.len(), false);
    }
    let mut c = Check { st, rec: raw, t, used, s: &mut scratch };
    for id in &t.walked {
        let id = *id as usize;
        c.walk(id);
        for k in c.range_of(id) {
            let at = c.s.found[k];
            c.fields_of(id, at, "", None);
        }
    }
    // The arguments, after the objects, whose kinds a pointer's is told by.
    for p in &plan.inputs {
        let Some(Val::Int(v)) = vals.get(p.j) else { continue };
        let v = *v;
        let r = &raw.inputs[p.record as usize];
        if let Some(why) = input_finding(r, v, p.size, p.limit) {
            if !marked_input(c.st, &p.where_) && !c.s.out.iter().any(|(k, _)| *k == p.label) {
                c.s.out.push((p.label.clone(), why));
            }
        }
        // The C runtime's functions are generic: a string, buffer or stream
        // argument is any of its kind, whatever the sessions happened to pass
        // (_stricmp's strings were all cities' names), so only its kind is
        // theirs to check (null or a pointer, above), not the object it points
        // to. The game's functions keep the rule.
        if !(v != 0 && tester_pointer(v) && !p.places.is_empty()) || plan.crt {
            continue;
        }
        // A pointer to an object of another kind than the games' (one the state
        // has as another base's, at none of the games' offsets).
        c.build_kinds();
        let matches = p.places.iter().any(|(base, off)| base.is_some_and(|b| c.has_kind((v - off) & M32, b)));
        if !matches {
            if let Some(other) = c.first_kind_at(v & M32) {
                let why = format!("a pointer to {other}, where the games' point to {}", p.games);
                if !marked_input(c.st, &p.where_) && !c.s.out.iter().any(|(k, _)| *k == p.label) {
                    c.s.out.push((p.label.clone(), why));
                }
            }
        }
        if let Some((Some(base), off)) = p.top {
            let from = if off != 0 { Some(v & M32) } else { None };
            c.fields_of(base as usize, (v - off) & M32, &p.arrow, from);
        }
    }
    st.ranges.clear();
    st.ranges.extend(scratch.out.drain(..).map(|(input, why)| (input, why, edge)));
    mem.ranges = scratch;
}

// What a state's check starts from: its parts apart, typed or by their records.
fn prepare(st: &State, raw: &RawRecord, s: &mut Scratch) {
    s.addrs.clear();
    s.addrs.resize(raw.bases.len(), (NOT_WALKED, 0));
    s.found.clear();
    s.checked.clear();
    s.typed.clear();
    s.owned.clear();
    s.spans.clear();
    s.parts.clear();
    s.record_parts.clear();
    s.out.clear();
    s.kinds_built = false;
    s.points_built = false;
    for slot in s.seen_slots.drain(..) {
        s.seen[slot as usize] = false;
    }
    if st.parts.is_empty() && st.typed_parts.is_empty() {
        return;
    }
    s.typed_spans.clear();
    for ((base, at), spans) in &st.typed_parts {
        s.typed_spans.extend(spans.iter().map(|(lo, hi)| (*lo, *hi, *at)));
        if let Some(id) = raw.base_id(base) {
            let from = s.spans.len() as u32;
            s.spans.extend_from_slice(spans);
            s.typed.insert(object_key(id, *at), (from, s.spans.len() as u32));
        }
    }
    s.typed_spans.sort_unstable();
    for p in &st.parts {
        let (lo, hi) = (p[0], p[1]);
        let owner = p.get(2).copied();
        if owner.is_some_and(|at| s.typed_spans.binary_search(&(lo, hi, at)).is_ok()) {
            continue;
        }
        s.parts.push(Part { lo, hi, owner: owner.unwrap_or(0), has_owner: owner.is_some() });
        if let Some(at) = owner {
            s.record_parts.push((at, lo, hi));
        }
    }
    s.parts.sort_unstable_by_key(|p| p.lo);
    s.record_parts.sort_unstable();
}

#[cfg(test)]
mod tests;
