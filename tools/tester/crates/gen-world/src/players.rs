//! The overrides suite's players (civ3/game/player.cpp): the states of the `player`
//! kind and the kinds that go with it (the tester's README).
//!
//! A player (world::PLAYER) of random bytes, with lists of nodes whose vtables have a
//! callback where their destructor is, arrays of the sizes the scenario's counts give
//! or none, the culture's and espionages' DataIOs with a vtable of the `record0` and
//! `record1` callbacks, which return their size plus 8 as a record's size, and a ring.
//! With it, as the code under test needs: a buffer for the record that the write
//! writes, of its size, or the record that the read reads, made for the save's format
//! and the player as the read goes through it, so that every count it reads is one
//! this module chose. The save's format, the scenario's counts and its BIQ version are
//! globals that the state sets (`player-count`).
//!
//! The edge states change one thing each from a player of the current format with
//! something in each part: each format, the arrays' flag, the block's record shorter,
//! longer, empty or of another FOURCC, each record version, each of the three records
//! failing, empty lists, negative counts and counts below the nodes there are, no
//! counts, the game's counts, landmasses, the ring empty, wrapping and starting below
//! 0 with items and without (the read keeps the start of an empty ring, and stores
//! below the items), and the scenario versions about 3.0 that decide the unit types'
//! count of the oldest saves.

use crate::cx::Guests;
use crate::world::{Field, PLAYER, PLAYER_FOURCC, PLAYER_RECORDS, TRIPLE_NODE, put_le, write_words};
use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{M32, Sparse, State};
use civ3_gen_checks::real_biq;

/// The save formats, (major, minor): the current, the oldest (minor 0) with and
/// without the second -1 array of the landmasses, a block to 0x1530, and the full
/// block before minors 3 and 6, which add the other lists.
pub const FORMATS: [(i64, i64); 9] = [(0x18, 0x0A), (0x10, 0), (0x0F, 0), (0x0E, 0), (0x11, 1), (0x15, 3), (0x16, 2), (0x16, 5), (0x17, 6)];
/// The scenario's versions (major, minor) for the oldest format: 12.08, two below 3.0,
/// 3.0, and 2 + 100 * 0.01f, below 3.0 at 53 bits (the loader takes a major of 2 to 12,
/// and any minor: scenario_load_file, 0x00594290).
pub const BIQ_VERSIONS: [(i64, i64); 5] = [(12, 8), (2, 99), (2, 0), (3, 0), (2, 100)];
/// The scenario's counts: base unit types, BLDG, GOOD, PRTO and spaceship parts.
pub const COUNT_GLOBALS: [&str; 5] = [
    "scenario_base_unit_type_count", "scenario_building_count", "scenario_good_count", "scenario_unit_type_count",
    "scenario_spaceship_part_count",
];
pub const GAME_COUNTS: [i64; 5] = [124, 83, 26, 141, 10];
/// The globals the kind sets.
pub const GLOBALS: [&str; 9] = [
    "save_major", "save_minor", "scenario_biq_major", "scenario_biq_minor", "scenario_base_unit_type_count",
    "scenario_building_count", "scenario_good_count", "scenario_unit_type_count", "scenario_spaceship_part_count",
];
/// The callbacks the player's vtables have: the nodes' destructor, and the records'
/// write, read and size.
pub const GUESTS: [(&str, i64); 4] = [("thiscall1", 0x00), ("record1", 0x08), ("record1", 0x0C), ("record0", 0x10)];

/// How the block's record differs from the player's.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum RecordMode {
    Exact,
    Short,
    Long,
    Empty,
    Fourcc,
}
/// The lists' counts.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum ListsMode {
    Some,
    Empty,
    Negative,
    Fewer,
}
/// The scenario's counts (`counts`).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CountsMode {
    Files,
    Least,
    Game,
    Bases,
}
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum RingMode {
    Some,
    Empty,
    Wraps,
    Below,
    BelowEmpty,
}

/// The player's parts.
#[derive(Clone, Copy, Debug)]
pub struct Choices {
    pub format: usize,
    pub flag: i64,
    pub record: RecordMode,
    pub version: i64,
    pub fails: Option<i64>,
    pub lists: ListsMode,
    pub counts: CountsMode,
    pub landmasses: i64,
    pub ring: RingMode,
    pub biq: usize,
}

pub const DEFAULT: Choices = Choices {
    format: 0,
    flag: 1,
    record: RecordMode::Exact,
    version: 4,
    fails: None,
    lists: ListsMode::Some,
    counts: CountsMode::Files,
    landmasses: 2,
    ring: RingMode::Some,
    biq: 0,
};

const fn format(format: usize) -> Choices {
    Choices { format, ..DEFAULT }
}
const fn flag(flag: i64) -> Choices {
    Choices { flag, ..DEFAULT }
}
const fn record_mode(record: RecordMode) -> Choices {
    Choices { record, ..DEFAULT }
}
const fn version(version: i64) -> Choices {
    Choices { version, ..DEFAULT }
}
const fn fails(k: i64) -> Choices {
    Choices { fails: Some(k), ..DEFAULT }
}
const fn lists_mode(lists: ListsMode) -> Choices {
    Choices { lists, ..DEFAULT }
}
const fn counts_mode(counts: CountsMode) -> Choices {
    Choices { counts, ..DEFAULT }
}
const fn landmasses(landmasses: i64) -> Choices {
    Choices { landmasses, ..DEFAULT }
}
const fn ring(ring: RingMode) -> Choices {
    Choices { ring, ..DEFAULT }
}
const fn biq(biq: usize) -> Choices {
    Choices { format: 1, biq, ..DEFAULT }
}

pub const EDGES: [Choices; 40] = [
    format(1), format(2), format(3), format(4), format(5), format(6), format(7), format(8),
    flag(0), flag(0x80),
    record_mode(RecordMode::Short), record_mode(RecordMode::Long), record_mode(RecordMode::Empty), record_mode(RecordMode::Fourcc),
    version(0), version(1), version(2), version(3), version(5), version(-1),
    fails(0), fails(1), fails(2),
    lists_mode(ListsMode::Empty), lists_mode(ListsMode::Negative), lists_mode(ListsMode::Fewer),
    counts_mode(CountsMode::Least), counts_mode(CountsMode::Game), counts_mode(CountsMode::Bases),
    landmasses(0), landmasses(1), landmasses(4),
    ring(RingMode::Empty), ring(RingMode::Wraps), ring(RingMode::Below), ring(RingMode::BelowEmpty),
    biq(1), biq(2), biq(3), biq(4),
];

/// The player's parts: the edge'th of EDGES, or random.
pub fn choices(rng: &mut Random, edge: Option<usize>) -> Choices {
    use RecordMode as R;
    if let Some(e) = edge {
        return EDGES[e];
    }
    Choices {
        format: if rng.random() < 0.5 { rng.randrange_to(FORMATS.len() as i64) as usize } else { 0 },
        flag: rng.choice(&[1, 1, 1, 0, 0x80]),
        record: rng.choice(&[R::Exact, R::Exact, R::Exact, R::Exact, R::Exact, R::Exact, R::Short, R::Long, R::Empty, R::Fourcc]),
        version: rng.choice(&[4, 4, 4, 0, 1, 2, 3, 5, -1]),
        fails: if rng.random() < 0.15 { Some(rng.randrange_to(3)) } else { None },
        lists: rng.choice(&[ListsMode::Some, ListsMode::Some, ListsMode::Empty, ListsMode::Negative, ListsMode::Fewer]),
        counts: rng.choice(&[CountsMode::Files, CountsMode::Files, CountsMode::Files, CountsMode::Least, CountsMode::Game, CountsMode::Bases]),
        landmasses: rng.choice(&[0, 1, 2, 3, 4]),
        ring: rng.choice(&[RingMode::Some, RingMode::Empty, RingMode::Wraps, RingMode::Below, RingMode::BelowEmpty]),
        biq: rng.randrange_to(BIQ_VERSIONS.len() as i64) as usize,
    }
}

/// The values of the globals the kind sets (`g`).
#[derive(Clone, Copy, Debug, Default)]
pub struct Globals {
    pub save_major: i64,
    pub save_minor: i64,
    pub biq_major: i64,
    pub biq_minor: i64,
    pub base_unit_types: i64,
    pub buildings: i64,
    pub goods: i64,
    pub unit_types: i64,
    pub spaceship_parts: i64,
}

impl Globals {
    /// A global's value by its name, None for one the kind doesn't set.
    pub fn get(&self, name: &str) -> Option<i64> {
        Some(match name {
            "save_major" => self.save_major,
            "save_minor" => self.save_minor,
            "scenario_biq_major" => self.biq_major,
            "scenario_biq_minor" => self.biq_minor,
            "scenario_base_unit_type_count" => self.base_unit_types,
            "scenario_building_count" => self.buildings,
            "scenario_good_count" => self.goods,
            "scenario_unit_type_count" => self.unit_types,
            "scenario_spaceship_part_count" => self.spaceship_parts,
            _ => return None,
        })
    }
}

/// `min(n)` or `rng.choice(n)` of a section's counts, or `fallback` where the install
/// has no BIQ files.
fn pick_count(rng: &mut Random, tag: &str, fallback: i64, mode: CountsMode) -> i64 {
    let counts = real_biq::counts(tag);
    let counts: &[i64] = if counts.is_empty() { &[fallback] } else { counts };
    if mode == CountsMode::Least { *counts.iter().min().unwrap() } else { rng.choice(counts) }
}

/// The scenario's counts into `g`, as the install's scenario files have them: the
/// least of each (Least), the game's (Game), any file's (Files), or with many strategy
/// copies (Bases), so that the read's choice of the two unit counts shows: a file's
/// unit types and its base types among them.
fn counts(rng: &mut Random, mode: CountsMode, g: &mut Globals) {
    if mode == CountsMode::Game {
        [g.base_unit_types, g.buildings, g.goods, g.unit_types, g.spaceship_parts] = GAME_COUNTS;
        return;
    }
    // The sections whose records the counts count (but the base unit types'): the
    // install's scenario files' counts of them are the real ones.
    g.buildings = pick_count(rng, "BLDG", 83, mode);
    g.goods = pick_count(rng, "GOOD", 26, mode);
    // A file's unit types (its PRTO records) and its base types among them, those that
    // are no strategy's copy (real_biq.unit_counts).
    let pairs = real_biq::unit_counts();
    let pairs: &[(i64, i64)] = if pairs.is_empty() { &[(141, 124)] } else { pairs };
    (g.unit_types, g.base_unit_types) = match mode {
        CountsMode::Least => *pairs.iter().min().unwrap(),
        CountsMode::Bases => {
            // The first of the largest, as Python's max.
            let mut best = pairs[0];
            for p in pairs {
                if p.0 - p.1 > best.0 - best.1 {
                    best = *p;
                }
            }
            best
        }
        _ => rng.choice(pairs),
    };
    // Ten spaceship parts, the rules' (RULE) in every file.
    g.spaceship_parts = 10;
}

/// The unit types' count the read uses: the scenario's version as the x87 has it at 53
/// bits, `fild` of the minor, times 0.01f, plus the major.
pub fn units_read(g: &Globals) -> i64 {
    if g.save_major >= 0x11 {
        return g.unit_types;
    }
    let v = g.biq_minor as f64 * (0.01f32 as f64) + g.biq_major as f64;
    if v < 3.0 { g.unit_types } else { g.base_unit_types }
}

#[inline]
fn s32(v: i64) -> i64 {
    v as i32 as i64
}

const LISTS: Field = PLAYER.f("lists");
const LISTS_1CD0: Field = PLAYER.f("lists_1cd0");
const LISTS_1ED0: Field = PLAYER.f("lists_1ed0");
const ARRAYS_ALLOCATED: Field = PLAYER.f("arrays_allocated");
const LANDMASS_COUNT: Field = PLAYER.f("landmass_count");
const RECORD_VERSION: Field = PLAYER.f("record_version");

/// The arrays by their fields, in `array_sizes`' dict order.
const ARRAYS: [Field; 16] = [
    PLAYER.f("building_counts"), PLAYER.f("unknown_15e0"), PLAYER.f("unknown_15e4"), PLAYER.f("unknown_15e8"),
    PLAYER.f("unknown_15ec"), PLAYER.f("unit_type_counts"), PLAYER.f("unknown_15f4"), PLAYER.f("unknown_15f8"),
    PLAYER.f("spaceship_parts"), PLAYER.f("unknown_1614"), PLAYER.f("unknown_1618"),
    PLAYER.f("unknown_1600"), PLAYER.f("unknown_1604"), PLAYER.f("unknown_1608"), PLAYER.f("unknown_160c"),
    PLAYER.f("cities_on_landmass"),
];
/// How many of ARRAYS the scenario's counts size, the others the landmasses.
const COUNTED_ARRAYS: usize = 11;

/// The arrays' bytes, in ARRAYS' order, as their counts give them.
pub fn array_sizes(g: &Globals, landmasses: i64) -> [i64; 16] {
    let (b, u, gd) = (g.buildings, g.unit_types, g.goods);
    let l = 4 * landmasses;
    [2 * b, 2 * b, 2 * b, 4 * b, b, 2 * u, 2 * u, 2 * u, 2 * g.spaceship_parts, 0x60 * gd, gd, l, l, l, l, l]
}

/// Placements one after another, dword-aligned, in a block of the data region.
pub struct Arena {
    pub at: i64,
    pub end: i64,
}

impl Arena {
    pub fn new(rng: &mut Random, lay: &mut Layout, size: i64) -> Result<Arena, GenError> {
        let at = lay.place(rng, size, 0)?;
        Ok(Arena { at, end: at + size })
    }

    #[inline]
    pub fn place(&mut self, n: i64) -> i64 {
        let a = self.at;
        self.at = (a + n + 3) & !3;
        assert!(self.at <= self.end, "the player's block is too small");
        a
    }
}

/// A player, its buffer or records as asked, and the globals' values: (player, buffer
/// or 0, records or 0, the globals).
pub fn make(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests, edge: Option<usize>, buffer: bool, records: bool) -> Result<(i64, i64, i64, Globals), GenError> {
    let ch = choices(rng, edge);
    let (save_major, save_minor) = FORMATS[ch.format];
    let mut g = Globals { save_major, save_minor, ..Globals::default() };
    counts(rng, ch.counts, &mut g);
    (g.biq_major, g.biq_minor) = BIQ_VERSIONS[ch.biq];
    let mut data = Sparse::new(PLAYER.size as usize);
    let thiscall1 = guests["thiscall1"].entry();
    let record1 = guests["record1"].entry();
    let record0 = guests["record0"].entry();
    // The player first, then what it points to, one after another in a block of their
    // own: placed at random, the small pieces would leave no room for the records.
    let player = lay.place(rng, PLAYER.size, 0)?;
    let mut nodes = [[0i64; 32]; 3];
    let mut total = 0;
    for row in &mut nodes {
        for n in row {
            *n = if ch.lists == ListsMode::Empty || rng.random() < 0.8 { 0 } else { rng.randrange(1, 4) };
            total += *n;
        }
    }
    let sizes = array_sizes(&g, ch.landmasses);
    let blocks: i64 = sizes.iter().map(|n| (n.max(&1) + 3) & !3).sum();
    let mut arena = Arena::new(rng, lay, 0x18 + blocks + TRIPLE_NODE * total)?;
    // The nodes' vtable, and the records'.
    let node_vt = arena.place(4);
    st.write_le(node_vt, thiscall1, 4);
    let record_vt = arena.place(0x14);
    write_words(st, record_vt + 8, &[record1, record1, record0]);
    let fourcc = if rng.random() < 0.9 { PLAYER_FOURCC } else { rng.getrandbits(32) };
    const { PLAYER.f("io") }.set_at(&mut data, fourcc, 2);
    ARRAYS_ALLOCATED.set(&mut data, ch.flag);
    LANDMASS_COUNT.set(&mut data, ch.landmasses);
    // The arrays, of the sizes their counts give, or none.
    for (f, n) in ARRAYS.iter().zip(sizes) {
        let mut a = 0;
        if rng.random() < 0.85 || edge.is_some() {
            a = arena.place(n.max(1));
        }
        f.set(&mut data, a);
    }
    // The lists: chains of nodes, their counts mostly theirs.
    for (field, ms) in [LISTS, LISTS_1CD0, LISTS_1ED0].into_iter().zip(&nodes) {
        for (k, m) in ms.iter().enumerate() {
            let m = *m;
            let mut count = m;
            if ch.lists == ListsMode::Negative && rng.random() < 0.3 {
                count = rng.choice(&[-1, -0x80000000]);
            } else if ch.lists == ListsMode::Fewer && m != 0 && rng.random() < 0.5 {
                count = rng.randrange_to(m);
            }
            let mut head = 0;
            for _ in 0..m {
                let node = arena.place(TRIPLE_NODE);
                st.write_le(node, node_vt, 4);
                st.write_le(node + 0x10, head, 4);
                head = node;
            }
            let base = 4 * k as i64;
            field.set_at(&mut data, count & M32, base + 1);
            field.set_at(&mut data, head, base + 2);
        }
    }
    // The records after the block: their DataIOs' sizes, which the callbacks return
    // plus 8; -8 for the one that fails.
    for (i, at) in PLAYER_RECORDS.into_iter().enumerate() {
        data.put_u32(at as usize, record_vt);
        data.put_u32(at as usize + 4, 0);
        let size = if ch.fails == Some(i as i64) { -8 } else { rng.choice(&[0x10, 0x20, 0x10, 0]) };
        data.put_u32(at as usize + 0xC, size);
    }
    let start = if matches!(ch.ring, RingMode::Below | RingMode::BelowEmpty) {
        -rng.randrange(1, 256)
    } else {
        // Both of these are drawn, as a dict and its .get's default are.
        let wraps = rng.randrange(200, 256);
        let any = rng.randrange_to(256);
        if ch.ring == RingMode::Wraps { wraps } else { any }
    };
    let wraps = rng.randrange(60, 300);
    let any = rng.randrange(1, 6);
    let count = match ch.ring {
        RingMode::Empty | RingMode::BelowEmpty => 0,
        RingMode::Wraps => wraps,
        _ => any,
    };
    const { PLAYER.f("ring_start") }.set(&mut data, start);
    const { PLAYER.f("ring_count") }.set(&mut data, count);
    st.write_sparse(player, &data);
    let (mut buf, mut recs) = (0, 0);
    // With 16 bytes of room after them.
    if buffer {
        let n = write_size(&data, &g) + 16;
        let align = rng.randrange_to(4);
        buf = lay.place(rng, n, align)?;
    }
    if records {
        let out = record(rng, &data, &g, &ch);
        let align = rng.randrange_to(4);
        recs = lay.place(rng, out.len() as i64 + 16, align)?;
        st.write(recs, &out);
    }
    Ok((player, buf, recs, g))
}

/// A field's 32 lists in the write's record: a count each, and the items of a count
/// above 0.
fn lists_bytes(data: &Sparse, field: Field) -> i64 {
    (0..32).map(|k| 4 + 12 * s32(field.get(data, 4 * k + 1)).max(0)).sum()
}

/// The bytes the write writes, as it goes through the player.
pub fn write_size(data: &Sparse, g: &Globals) -> i64 {
    let mut n = 0x159C + 8 + lists_bytes(data, LISTS) + array_bytes(data, g);
    for at in PLAYER_RECORDS {
        let r = s32(data.unpack1("<i", at as usize + 0xC) + 8);
        if r == 0 {
            return n;
        }
        n += r;
    }
    n += 4 + 4 * s32(const { PLAYER.f("ring_count") }.get(data, 0)).max(0);
    n + lists_bytes(data, LISTS_1CD0) + lists_bytes(data, LISTS_1ED0) + 0x24
}

/// The arrays' bytes the write writes.
pub fn array_bytes(data: &Sparse, g: &Globals) -> i64 {
    let mut n = 0;
    if ARRAYS_ALLOCATED.get(data, 0) != 0 {
        let sizes = array_sizes(g, 0);
        for k in 0..COUNTED_ARRAYS {
            if ARRAYS[k].get(data, 0) != 0 {
                n += sizes[k];
            }
        }
    }
    let m = s32(LANDMASS_COUNT.get(data, 0));
    if m != 0 {
        for f in &ARRAYS[COUNTED_ARRAYS..] {
            if f.get(data, 0) != 0 {
                n += 4 * m;
            }
        }
    }
    n
}

/// `lists()`: a count and its items for each of 32 lists.
fn record_lists(rng: &mut Random, lists: ListsMode, out: &mut Vec<u8>) {
    for _ in 0..32 {
        let mut c = if lists == ListsMode::Empty || rng.random() < 0.8 { 0 } else { rng.randrange(1, 4) };
        if lists == ListsMode::Negative && rng.random() < 0.2 {
            c = rng.choice(&[-1, -0x80000000]);
        }
        out.extend_from_slice(&(c as u32).to_le_bytes());
        rng.randbytes_into(12 * c.max(0) as usize, out);
    }
}

/// The bytes the read reads, as it goes through them.
pub fn record(rng: &mut Random, data: &Sparse, g: &Globals, ch: &Choices) -> Vec<u8> {
    let (major, minor) = (g.save_major, g.save_minor);
    let fourcc = if ch.record != RecordMode::Fourcc { PLAYER_FOURCC } else { PLAYER_FOURCC ^ 0x20 };
    let mut out = Vec::new();
    let resize = |n: i64| match ch.record {
        RecordMode::Short => n - 1,
        RecordMode::Long => n + 4,
        RecordMode::Empty => 0,
        _ => n,
    };
    // The read clears the version first; only the full block has it. The block's read
    // leaves the flag and the landmasses this module chose, whichever of its bytes it
    // copies, so what the rest depends on is known without a copy of the player.
    let mut version = 0;
    if minor == 0 {
        out.extend_from_slice(&(fourcc as u32).to_le_bytes());
        out.extend_from_slice(&(resize(0x110) as u32).to_le_bytes());
        rng.randbytes_into(0x110, &mut out);
        let at = out.len() as i64;
        rng.randbytes_into(0x24 + 0x1040, &mut out);
        put_le(&mut out, at + 0x24 + LANDMASS_COUNT.off - 0x188, ch.landmasses, 4);
        out[(at + 0x24 + ARRAYS_ALLOCATED.off - 0x188) as usize] = ch.flag as u8;
    } else {
        let size = if major < 0x16 { 0x1594 } else { 0x159C };
        let n = resize(size);
        out.extend_from_slice(&(fourcc as u32).to_le_bytes());
        out.extend_from_slice(&(n as u32).to_le_bytes());
        rng.randbytes_into(n as usize, &mut out);
        let room = n.min(size);
        let fields = [(ARRAYS_ALLOCATED, ch.flag), (LANDMASS_COUNT, ch.landmasses), (RECORD_VERSION, ch.version)];
        for (f, value) in fields {
            let off = f.off - 0x1C;
            if off + f.width <= room {
                put_le(&mut out, 8 + off, value, f.width as usize);
                if f.off == RECORD_VERSION.off {
                    version = ch.version;
                }
            }
        }
    }
    if ch.record == RecordMode::Fourcc {
        return out;
    }
    record_lists(rng, ch.lists, &mut out);
    if ch.flag != 0 {
        let (b, u, r, gd) = (g.buildings, g.unit_types, g.spaceship_parts, g.goods);
        // The arrays are allocated again by the counts, where they are not 0.
        if b != 0 {
            rng.randbytes_into(11 * b as usize, &mut out);
        }
        if units_read(g) != 0 && u != 0 {
            rng.randbytes_into(6 * units_read(g) as usize, &mut out);
        }
        if r != 0 {
            rng.randbytes_into(2 * r as usize, &mut out);
        }
        if gd != 0 {
            rng.randbytes_into(0x61 * gd as usize, &mut out);
        }
    }
    let m = ch.landmasses;
    if m > 0 {
        rng.randbytes_into((4 * m * if major >= 0x0F { 5 } else { 4 }) as usize, &mut out);
    }
    for at in PLAYER_RECORDS {
        let r = s32(data.unpack1("<i", at as usize + 0xC) + 8);
        if r == 0 {
            return out;
        }
        rng.randbytes_into(r as usize, &mut out);
    }
    // Both are drawn, as a dict and its .get's default are.
    let wraps = rng.randrange(250, 300);
    let any = rng.randrange(1, 6);
    let ring = match ch.ring {
        RingMode::Empty => 0,
        RingMode::Wraps => wraps,
        _ => any,
    };
    out.extend_from_slice(&(ring as u32).to_le_bytes());
    rng.randbytes_into(4 * ring as usize, &mut out);
    if minor >= 3 {
        record_lists(rng, ch.lists, &mut out);
    }
    if minor >= 6 {
        record_lists(rng, ch.lists, &mut out);
    }
    let words = i64::from(version >= 1) * 4 + i64::from(version >= 2) * 2 + i64::from(version >= 3) * 2 + i64::from(version >= 4);
    rng.randbytes_into(4 * words as usize, &mut out);
    out
}
