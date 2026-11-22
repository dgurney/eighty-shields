//! The save's GAME and HIST records (civ3/game/game_record.cpp, civ3/game/history_record.cpp):
//! the game object and the history at their globals, as the ecx of their functions, the bytes
//! their reads read and their writes write, and the count of continents that the read allocates
//! for.
//!
//! - game-record: the game object (game.h) at its global, as the save's functions find it: its
//!   DataIO's FOURCC GAME, its arrays by continent and by the scenario's TECH, BLDG and PRTO
//!   records, of the real games' elements (objects::game_element), each set exactly where its
//!   count is not 0 (the resets and the read allocate them so, and crash on a failed
//!   allocation), its date and plague, whose vtables are callbacks (VTABLE): the records'
//!   write, read and size, and the date's read of record version 1; the scenario's counts as
//!   the install's scenario files have them (real_biq), and for the read the save's format and
//!   the BIQ's version. Before the read the object holds arrays or (a fresh object's) none;
//!   for the allocations, none where they allocate, as the read has freed them;
//! - game-record-bytes: for the read, the GAME record of the format: its block exact, 8 bytes
//!   or more short, longer, empty or of another FOURCC (whose read fails), then the arrays as
//!   the read takes them, of the counts it finds then (the record's, the object's where the
//!   record is short, or 0 where the read clears it), the date's and plague's records of the
//!   record's version, or failing (a size of -8), and the two dwords; for the write, room for
//!   what it writes;
//! - game-kinds: for game_reset, the game's arrays by building, unit type and tech, none or of
//!   the last scenario's counts, and the scenario's counts, as the install's files have them;
//! - game-record-count: the continents that the read allocates for, the record's count:
//!   none, one, a few or many;
//! - history-record: the history (score.h) at its global: for the read empty, as the save's
//!   read has the history's clear leave it; else a list of turns of the players in the game,
//!   each with its arrays, the victory points' where the game's flags (Game+0x24, a real game's)
//!   are a game of victory points;
//! - history-record-bytes: for the read, the HIST record of a few such turns; for the write,
//!   room for what it writes.
//!
//! The read's game_reset_building_arrays frees and makes anew the arrays by building but the
//! wonders', by unit type and the second by tech, which the read then reads into.

use crate::d;
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::random::Random;
use civ3_gen::state::Sparse;
use civ3_gen_checks::real_biq;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::game_element;
use civ3_gen_world::players::BIQ_VERSIONS;

// The game object (game.h).
const GAME_SIZE: i64 = 0x518;
const GAME_FLAGS: i64 = 0x24;
const GAME_CONTINENT_COUNT: usize = 0x140;
const GAME_UNKNOWN_36C: usize = 0x36C;
const GAME_DATE: usize = 0x370;
const GAME_PLAGUE: usize = 0x3E0;
const GAME_UNKNOWN_4E8: usize = 0x4E8;
const GAME_PER_CONTINENT: usize = 0x4F0;
const GAME_PER_TECH_1: usize = 0x4F4;
const GAME_PER_BUILDING_1: usize = 0x4F8;
const GAME_PER_BUILDING_2: usize = 0x4FC;
const GAME_PER_BUILDING_3: usize = 0x500;
const GAME_PER_BUILDING_4: usize = 0x504;
const GAME_PER_UNIT_TYPE_1: usize = 0x508;
const GAME_PER_UNIT_TYPE_2: usize = 0x50C;
const GAME_PER_TECH_2: usize = 0x510;
// The GAME record's block from 0x1c: to 0x36b, and before major 21 to 0x339; the continents'
// count and the record version in it.
const BLOCK: usize = 0x1C;
const FULL_BLOCK: i64 = 0x350;
const SHORT_BLOCK: i64 = 0x31E;
const CONTINENTS_IN_BLOCK: usize = GAME_CONTINENT_COUNT - BLOCK;
const VERSION_IN_BLOCK: usize = 0x33C - BLOCK;
// The save formats whose reads differ (game_record.cpp).
const FIRST_MAJOR_WITH_VERSION: i64 = 0x15;
const FIRST_MAJOR_WITH_CLEARED_BLOCK: i64 = 0x12;
const FIRST_MAJOR_WITH_UNIT_TYPES: i64 = 0x11;
// A DataIO's fields (dataio.h).
const IO_LAST_ERROR: usize = 0x04;
const IO_FOURCC: usize = 0x08;
const IO_SIZE: usize = 0x0C;
const IO_BEGIN: usize = 0x14;
const IO_END: usize = 0x18;
// The date's block, 0x1c to 0x6f, and the plague's two, 0x1c to 0x1f and 0x20 to 0x27 (game.h).
const DATE_BLOCK: i64 = 0x54;
const PLAGUE_BLOCKS: [(i64, i64); 2] = [(0x1C, 4), (0x20, 8)];
// The plague's size and its dates (game.h).
const PLAGUE_SIZE: usize = 0x108;
const PLAGUE_START: usize = 0x28;
const PLAGUE_CHECKED: usize = 0x98;
// The vtable of the date and the plague: the scalar deleting destructor, which nothing here
// calls, and the records' write, read and size, and the date's read of record version 1.
const VTABLE: &[(&str, Option<i64>)] =
    &[("thiscall1", Some(0)), ("record_write", Some(8)), ("record_read", Some(0xC)), ("record0", Some(0x10)), ("record1", Some(0x14))];
const VTABLE_WORDS: usize = 6;
// What the callbacks return at most: record_write's 0x3c, and a record's size with its header.
const CALLBACK_MOST: i64 = 0x40;
// The bytes after a record that its functions never reach, room for an overrun to show.
const SLACK: i64 = 0x20;

// The history (score.h) and its turns.
const HISTORY_SIZE: usize = 0x40;
const HISTORY_TURN_COUNT: usize = 0x1C;
const HISTORY_PLAYERS: usize = 0x20;
const HISTORY_FIRST: usize = 0x24;
const HISTORY_LAST: usize = 0x28;
const TURN_SIZE: usize = 0x28;
// Game::flags of a game of victory points, whose turns have their array.
const POINT_GAMES: i64 = 0x26000;
// The flags of the recorded games (game_update_score_averages' entry in overrides.toml), with
// victory points and without.
const FLAGS: [i64; 8] = [0x4811F, 0x481DF, 0x42209, 0x48000, 0x5A000, 0x6E000, 0x58015, 0x7E01F];

/// The save format (major) of the read: the current, the last two before it, the first
/// with the record version, and before it, the first whose block's rest is cleared and
/// before it, the first with the unit types' count, and before it, the oldest the loader
/// takes (save.cpp's read_header).
const MAJORS: [i64; 9] = [0x18, 0x17, 0x16, 0x15, 0x14, 0x12, 0x11, 0x10, OLDEST_MAJOR];
const OLDEST_MAJOR: i64 = 0x0E;

/// How the read's record of the block differs from the block.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Record {
    Exact,
    /// Shorter by 8 bytes, so that the read's result (with the header) is the block's size.
    Short8,
    /// 0x100 bytes, short of the continents' count, which the read clears or keeps.
    Cut,
    Long,
    Empty,
    Fourcc,
}

/// The scenario's counts: a file's, the least, or the file with the most strategy copies,
/// whose unit types and base unit types differ the most (players.rs's).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Counts {
    Files,
    Least,
    Bases,
}

#[derive(Clone, Copy, Debug)]
struct Choices {
    major: i64,
    biq: usize,
    counts: Counts,
    record: Record,
    version: i64,
    /// The record's count of continents.
    continents: i64,
    /// The object holds arrays before the read.
    prior: bool,
    date_fails: bool,
    plague_fails: bool,
    plague_block: usize,
}

const DEFAULT: Choices = Choices {
    major: 0x18,
    biq: 0,
    counts: Counts::Files,
    record: Record::Exact,
    version: 5,
    continents: 12,
    prior: true,
    date_fails: false,
    plague_fails: false,
    plague_block: 1,
};

const fn major(major: i64) -> Choices {
    Choices { major, ..DEFAULT }
}
const fn biq(biq: usize) -> Choices {
    Choices { major: 0x10, biq, ..DEFAULT }
}
const fn record(record: Record) -> Choices {
    Choices { record, ..DEFAULT }
}
const fn old_record(record: Record) -> Choices {
    Choices { major: 0x10, record, ..DEFAULT }
}
const fn version(version: i64) -> Choices {
    Choices { version, ..DEFAULT }
}
const fn continents(continents: i64) -> Choices {
    Choices { continents, ..DEFAULT }
}
const fn counts(counts: Counts) -> Choices {
    Choices { counts, ..DEFAULT }
}

const EDGES: [Choices; 32] = [
    major(0x17), major(0x16), major(0x15), major(0x14), major(0x12), major(0x11), major(0x10), major(OLDEST_MAJOR),
    biq(1), biq(2), biq(3), biq(4),
    record(Record::Short8), record(Record::Cut), record(Record::Long), record(Record::Empty), record(Record::Fourcc),
    old_record(Record::Short8), old_record(Record::Cut), old_record(Record::Fourcc),
    version(0), version(1), version(2), version(3), version(4), version(6),
    continents(0), continents(1),
    Choices { prior: false, ..DEFAULT },
    counts(Counts::Least), counts(Counts::Bases),
    Choices { date_fails: true, plague_fails: true, plague_block: 0, ..DEFAULT },
];

fn choices(rng: &mut Random, edge: Option<usize>) -> Choices {
    if let Some(e) = edge {
        return EDGES[e];
    }
    use Record as R;
    Choices {
        major: if rng.random() < 0.5 { MAJORS[0] } else { rng.choice(&MAJORS[1..]) },
        biq: rng.randrange_to(BIQ_VERSIONS.len() as i64) as usize,
        counts: rng.choice(&[Counts::Files, Counts::Files, Counts::Files, Counts::Least, Counts::Bases]),
        record: rng.choice(&[R::Exact, R::Exact, R::Exact, R::Exact, R::Exact, R::Short8, R::Cut, R::Long, R::Empty, R::Fourcc]),
        version: rng.choice(&[5, 5, 5, 0, 1, 2, 3, 4, 6]),
        continents: rng.choice(&[0, 1, 2, 5, 12, 30, 64]),
        prior: rng.random() < 0.8,
        date_fails: rng.random() < 0.08,
        plague_fails: rng.random() < 0.08,
        plague_block: rng.randrange_to(2) as usize,
    }
}

/// The scenario's counts, as the install's scenario files have them.
#[derive(Clone, Copy, Debug)]
struct Scenario {
    techs: i64,
    buildings: i64,
    unit_types: i64,
    base_unit_types: i64,
}

fn pick(rng: &mut Random, tag: &str, fallback: i64, least: bool) -> i64 {
    let counts = real_biq::counts(tag);
    let counts: &[i64] = if counts.is_empty() { &[fallback] } else { counts };
    if least { *counts.iter().min().unwrap() } else { rng.choice(counts) }
}

fn scenario(rng: &mut Random, mode: Counts) -> Scenario {
    let least = mode == Counts::Least;
    let techs = pick(rng, "TECH", 83, least);
    let buildings = pick(rng, "BLDG", 83, least);
    // A file's unit types (its PRTO records) and its base types among them (real_biq::unit_counts).
    let pairs = real_biq::unit_counts();
    let pairs: &[(i64, i64)] = if pairs.is_empty() { &[(141, 124)] } else { pairs };
    let (unit_types, base_unit_types) = match mode {
        Counts::Least => *pairs.iter().min().unwrap(),
        Counts::Bases => {
            let mut best = pairs[0];
            for p in pairs {
                if p.0 - p.1 > best.0 - best.1 {
                    best = *p;
                }
            }
            best
        }
        Counts::Files => rng.choice(pairs),
    };
    Scenario { techs, buildings, unit_types, base_unit_types }
}

/// The PRTO arrays' count the read takes: the BIQ's version as the x87 has it at 53 bits,
/// `fild` of the minor, times 0.01f, plus the major, for a save before major 17 (players.rs's).
fn units_read(ch: &Choices, s: &Scenario) -> i64 {
    if ch.major >= FIRST_MAJOR_WITH_UNIT_TYPES {
        return s.unit_types;
    }
    let (biq_major, biq_minor) = BIQ_VERSIONS[ch.biq];
    let v = biq_minor as f64 * (0.01f32 as f64) + biq_major as f64;
    if v < 3.0 { s.unit_types } else { s.base_unit_types }
}

/// What the game kind made, for the bytes after it.
#[derive(Clone, Copy)]
struct GameWorld {
    ch: Choices,
    s: Scenario,
    /// The object's count of continents before the call.
    prior_continents: i64,
    /// The plague's block's size, which its record's read copies.
    plague_size: i64,
}

/// An array of n elements of the game's array at `offset`, by their size (4, or 1 for the
/// wonders' flags), placed.
fn array(cx: &mut Cx, offset: usize, n: i64) -> Result<i64, GenError> {
    let size = if offset == GAME_PER_BUILDING_2 { 1 } else { 4 };
    let a = cx.lay.place(cx.rng, (size * n).max(1), 0)?;
    let bytes = elements(cx.rng, offset, n);
    cx.st.write(a, &bytes);
    Ok(a)
}

fn elements(rng: &mut Random, offset: usize, n: i64) -> Vec<u8> {
    let mut out = Vec::new();
    for _ in 0..n {
        // The wonders' flags are 0 or 1 (game_set_wonder_built's callers).
        if offset == GAME_PER_BUILDING_2 {
            out.push(rng.choice(&[0, 0, 1]));
        } else {
            out.extend(d(game_element(rng, offset as i64)));
        }
    }
    out
}

fn vtable(cx: &mut Cx) -> Result<i64, GenError> {
    let mut words = [0i64; VTABLE_WORDS];
    for w in &mut words {
        *w = cx.rng.getrandbits(32);
    }
    for (g, o) in VTABLE {
        words[o.unwrap() as usize / 4] = cx.guests[*g].entry();
    }
    let at = cx.lay.place(cx.rng, 4 * VTABLE_WORDS as i64, 0)?;
    let out: Vec<u8> = words.iter().flat_map(|w| d(*w)).collect();
    cx.st.write(at, &out);
    Ok(at)
}

/// A DataIO in place in the object: its vtable, FOURCC and block.
fn dataio(data: &mut Sparse, at: usize, object: i64, vtable: i64, fourcc: &[u8; 4], first: i64, size: i64) {
    data.put_u32(at, vtable);
    data.put_u32(at + IO_LAST_ERROR, 0);
    data.put(at + IO_FOURCC, fourcc);
    data.put_u32(at + IO_SIZE, size);
    data.put_u32(at + IO_BEGIN, object + at as i64 + first);
    data.put_u32(at + IO_END, object + at as i64 + first + size - 4);
}

fn game_value(cx: &mut Cx, edge: Option<usize>) -> Result<Val, GenError> {
    // The read and the reset allocate unchecked: a failed allocation crashes them in the
    // clears that follow, so the allocations' only caller crashes on one too.
    cx.ctx.allocations_hold = true;
    let function = cx.ctx.function.clone();
    let read = function == "game_read";
    let ch = choices(cx.rng, edge);
    let s = scenario(cx.rng, ch.counts);
    let game = cx.places["game"];
    for (name, v) in [("scenario_tech_count", s.techs), ("scenario_building_count", s.buildings), ("scenario_unit_type_count", s.unit_types)] {
        cx.st.write32(cx.places[name], v);
    }
    if read {
        cx.st.write32(cx.places["save_major"], ch.major);
        if ch.major < FIRST_MAJOR_WITH_UNIT_TYPES {
            let (biq_major, biq_minor) = BIQ_VERSIONS[ch.biq];
            cx.st.write32(cx.places["scenario_biq_major"], biq_major);
            cx.st.write32(cx.places["scenario_biq_minor"], biq_minor);
            cx.st.write32(cx.places["scenario_base_unit_type_count"], s.base_unit_types);
        }
    }
    let mut data = Sparse::new(GAME_SIZE as usize);
    data.put(IO_FOURCC, b"GAME");
    data.put_u32(IO_LAST_ERROR, 0);
    // The arrays the allocations make are none, as the read has freed them; the read's frees
    // the object's where it holds them; the write's and the size's are the game's.
    let freed: &[usize] = match function.as_str() {
        "game_allocate_continents" => &[GAME_PER_CONTINENT],
        "game_allocate_tech_array" => &[GAME_PER_TECH_1],
        "game_allocate_wonder_arrays" => &[GAME_PER_BUILDING_1, GAME_PER_BUILDING_2],
        // The kinds' allocation follows their free (game_reset_building_arrays).
        "game_allocate_kind_arrays" => {
            &[GAME_PER_BUILDING_3, GAME_PER_BUILDING_4, GAME_PER_UNIT_TYPE_1, GAME_PER_UNIT_TYPE_2, GAME_PER_TECH_2]
        }
        "game_read" if !ch.prior => &[GAME_PER_CONTINENT, GAME_PER_TECH_1, GAME_PER_BUILDING_1, GAME_PER_BUILDING_2],
        _ => &[],
    };
    let prior_continents = if freed.contains(&GAME_PER_CONTINENT) { 0 } else { cx.rng.choice(&[1, 3, 12, 30]) };
    data.put_u32(GAME_CONTINENT_COUNT, prior_continents);
    let counted = [
        (GAME_PER_CONTINENT, prior_continents),
        (GAME_PER_TECH_1, s.techs),
        (GAME_PER_BUILDING_1, s.buildings),
        (GAME_PER_BUILDING_2, s.buildings),
        (GAME_PER_BUILDING_3, s.buildings),
        (GAME_PER_BUILDING_4, s.buildings),
        (GAME_PER_UNIT_TYPE_1, s.unit_types),
        (GAME_PER_UNIT_TYPE_2, s.unit_types),
        (GAME_PER_TECH_2, s.techs),
    ];
    for (offset, n) in counted {
        let a = if n == 0 || freed.contains(&offset) { 0 } else { array(cx, offset, n)? };
        data.put_u32(offset, a);
    }
    // The date and the plague, with the callbacks' vtable.
    let table = vtable(cx)?;
    dataio(&mut data, GAME_DATE, game, table, b"DATE", BLOCK as i64, DATE_BLOCK);
    let (first, plague_size) = PLAGUE_BLOCKS[ch.plague_block];
    dataio(&mut data, GAME_PLAGUE, game, table, b"PLGI", first, plague_size);
    // The two dwords after them: the constructor's 2 at 0x4e8 mostly, or the real games' 1.
    data.put_u32(GAME_UNKNOWN_36C, cx.rng.choice(&[0, 0, 1, 3]));
    data.put_u32(GAME_UNKNOWN_4E8, cx.rng.choice(&[2, 2, 1]));
    cx.st.write_sparse(game, &data);
    cx.ctx.set(GameWorld { ch, s, prior_continents, plague_size });
    Ok(Val::Int(game))
}

/// The game's arrays by kind (game-kinds), for game_reset, which frees them and makes them
/// anew for the scenario's counts (game_reset_building_arrays): the counts as the install's
/// scenario files have them, and each array none, as a first game's object holds them, or of
/// the count of the scenario the last game played. The arrays by building's first is the value,
/// for the game's 0x500.
fn kinds_value(cx: &mut Cx) -> Result<Val, GenError> {
    // The reset allocates unchecked and clears what it allocated.
    cx.ctx.allocations_hold = true;
    let s = scenario(cx.rng, Counts::Files);
    for (name, v) in [("scenario_tech_count", s.techs), ("scenario_building_count", s.buildings), ("scenario_unit_type_count", s.unit_types)] {
        cx.st.write32(cx.places[name], v);
    }
    let game = cx.places["game"];
    let first_game = cx.rng.random() < 0.2;
    let last = scenario(cx.rng, Counts::Files);
    let mut first = 0;
    for (offset, n) in [
        (GAME_PER_BUILDING_3, last.buildings),
        (GAME_PER_BUILDING_4, last.buildings),
        (GAME_PER_UNIT_TYPE_1, last.unit_types),
        (GAME_PER_UNIT_TYPE_2, last.unit_types),
        (GAME_PER_TECH_2, last.techs),
    ] {
        let a = if first_game || n == 0 { 0 } else { array(cx, offset, n)? };
        if offset == GAME_PER_BUILDING_3 {
            first = a;
        } else {
            cx.st.write32(game + offset as i64, a);
        }
    }
    Ok(Val::Int(first))
}

/// A record's header: its FOURCC and size.
fn header(out: &mut Vec<u8>, fourcc: &[u8; 4], size: i64) {
    out.extend(fourcc);
    out.extend(d(size));
}

/// The GAME record the read reads, for the object and the choices.
fn read_record(rng: &mut Random, w: &GameWorld) -> Vec<u8> {
    let ch = &w.ch;
    let block = if ch.major < FIRST_MAJOR_WITH_VERSION { SHORT_BLOCK } else { FULL_BLOCK };
    let recorded = match ch.record {
        Record::Exact | Record::Fourcc => block,
        Record::Short8 => block - 8,
        Record::Cut => 0x100,
        Record::Long => block + 0x10,
        Record::Empty => 0,
    };
    let mut body = rng.randbytes(recorded as usize);
    let mut put = |at: usize, v: i64| {
        if at + 4 <= body.len() {
            body[at..at + 4].copy_from_slice(&d(v));
        }
    };
    put(CONTINENTS_IN_BLOCK, ch.continents);
    put(VERSION_IN_BLOCK, ch.version);
    let mut out = Vec::new();
    header(&mut out, if ch.record == Record::Fourcc { b"GAMX" } else { b"GAME" }, recorded);
    out.extend(&body);
    // What the block holds after the read: the record's bytes it copied, the clear's zeros
    // past the read's result (the record's size with its header) before major 18, the
    // object's bytes between, and a record version of 0 where the record has none.
    let failed = ch.record == Record::Fourcc;
    let copied = if failed { 0 } else { recorded.min(block) as usize };
    let result = if failed { 0 } else { recorded + 8 };
    let cleared = ch.major < FIRST_MAJOR_WITH_CLEARED_BLOCK && result < block;
    let field = |at: usize, prior: i64| -> i64 {
        if at + 4 <= copied {
            i64::from(u32::from_le_bytes(body[at..at + 4].try_into().unwrap()) as i32)
        } else if cleared && at as i64 >= result {
            0
        } else {
            prior
        }
    };
    let continents = field(CONTINENTS_IN_BLOCK, w.prior_continents);
    let version = if block == FULL_BLOCK { field(VERSION_IN_BLOCK, 0) } else { 0 };
    // The arrays, from the read's result on (the record's start where it failed).
    let mut arrays = Vec::new();
    let s = &w.s;
    if continents != 0 {
        arrays.extend(elements(rng, GAME_PER_CONTINENT, continents));
    }
    if s.techs != 0 {
        arrays.extend(elements(rng, GAME_PER_TECH_1, s.techs));
    }
    if s.buildings != 0 {
        for offset in [GAME_PER_BUILDING_1, GAME_PER_BUILDING_2, GAME_PER_BUILDING_3, GAME_PER_BUILDING_4] {
            arrays.extend(elements(rng, offset, s.buildings));
        }
    }
    let units = units_read(ch, s);
    if units != 0 {
        for offset in [GAME_PER_UNIT_TYPE_1, GAME_PER_UNIT_TYPE_2] {
            arrays.extend(elements(rng, offset, units));
        }
    }
    if s.techs != 0 {
        arrays.extend(elements(rng, GAME_PER_TECH_2, s.techs));
    }
    // The date's record, its block's size (record version 1's read steps over the date's
    // size), the plague's, and the dwords.
    let mut rest = Vec::new();
    if version >= 1 {
        let size = if ch.date_fails && version >= 2 { -8 } else { DATE_BLOCK };
        header(&mut rest, b"DATE", size);
        rest.extend(rng.randbytes(size.max(0) as usize));
    }
    if version >= 3 {
        let size = if ch.plague_fails { -8 } else { w.plague_size };
        header(&mut rest, b"PLGI", size);
        rest.extend(rng.randbytes(size.max(0) as usize));
    }
    if version >= 4 {
        rest.extend(d(rng.choice(&[0, 1, 3])));
    }
    if version >= 5 {
        rest.extend(d(rng.choice(&[2, 0, 1])));
    }
    // A failed read reads the arrays and the rest from the record's start, over the record.
    if failed {
        let tail = out.len().max(arrays.len() + rest.len());
        out.resize(tail, 0);
    } else {
        let at = result as usize;
        out.resize(out.len().max(at), 0);
        out.truncate(at);
        out.extend(arrays);
        out.extend(rest);
    }
    out.extend(rng.randbytes(SLACK as usize));
    out
}

/// The bytes the write writes at most.
fn write_room(w: &GameWorld) -> i64 {
    let s = &w.s;
    let arrays = 4 * w.prior_continents + 8 * s.techs + 13 * s.buildings + 8 * s.unit_types;
    FULL_BLOCK + 8 + arrays + 2 * CALLBACK_MOST + 8 + SLACK
}

fn game_bytes(cx: &mut Cx) -> Result<Val, GenError> {
    let w = *cx.ctx.get::<GameWorld>().expect("game-record-bytes needs a game-record before it");
    if cx.ctx.function == "game_read" {
        let data = read_record(cx.rng, &w);
        let a = cx.lay.place(cx.rng, data.len() as i64, 0)?;
        cx.st.write(a, &data);
        return Ok(Val::Int(a));
    }
    let room = write_room(&w);
    Ok(Val::Int(cx.lay.place(cx.rng, room, 0)?))
}

/// How the plague's read finds its two blocks' records: as written, the first or the second
/// of another FOURCC (whose read fails, and the rest is read from where it stopped), or of
/// another size.
const PLAGUE_EDGES: [(usize, &[u8; 4], i64); 5] = [(2, b"PLGI", 0), (0, b"PLGX", 0), (1, b"PLGX", 0), (0, b"PLGI", 8), (1, b"PLGI", 4)];

/// The plague (game.h's Plague) at the game's 0x3e0, as the game's constructor makes it: its
/// DataIO of FOURCC PLGI and its block as its last call left it, its dates', whose vtable has
/// the callbacks (VTABLE), and its three dwords.
fn plague_value(cx: &mut Cx, edge: Option<usize>) -> Result<Val, GenError> {
    cx.ctx.allocations_hold = true;
    let at = cx.places["game"] + GAME_PLAGUE as i64;
    let mut data = Sparse::new(PLAGUE_SIZE);
    let (first, size) = PLAGUE_BLOCKS[cx.rng.randrange_to(2) as usize];
    dataio(&mut data, 0, at, cx.places["plague_vtable"], b"PLGI", first, size);
    let table = vtable(cx)?;
    dataio(&mut data, PLAGUE_START, at, table, b"DATE", BLOCK as i64, DATE_BLOCK);
    dataio(&mut data, PLAGUE_CHECKED, at, table, b"DATE", BLOCK as i64, DATE_BLOCK);
    // Its dwords: the plagues that have ended (the real games' none or one), and the two the
    // constructor clears and nothing else sets but a saved game's record.
    data.put_u32(0x1C, 0);
    data.put_u32(0x20, cx.rng.randrange_to(2));
    data.put_u32(0x24, 0);
    cx.st.write_sparse(at, &data);
    cx.ctx.set(PlagueEdge(edge.unwrap_or_else(|| if cx.rng.random() < 0.8 { 0 } else { cx.rng.randrange(1, PLAGUE_EDGES.len() as i64) as usize })));
    Ok(Val::Int(at))
}

#[derive(Clone, Copy)]
struct PlagueEdge(usize);

/// For the read, its two records (PLAGUE_EDGES) and its dates'; for the write, room for them
/// and the dates' records, which the callbacks stand for.
fn plague_bytes(cx: &mut Cx) -> Result<Val, GenError> {
    let PlagueEdge(e) = *cx.ctx.get::<PlagueEdge>().expect("plague-record-bytes needs a plague-record before it");
    if cx.ctx.function != "plague_read" {
        return Ok(Val::Int(cx.lay.place(cx.rng, 2 * 8 + 12 + 2 * CALLBACK_MOST + SLACK, 0)?));
    }
    let (which, fourcc, size) = PLAGUE_EDGES[e];
    let mut out = Vec::new();
    for (k, n) in [(0, 4), (1, 8)] {
        let tag = if which == k { fourcc } else { b"PLGI" };
        let n = if which == k && size != 0 { size } else { n };
        header(&mut out, tag, n);
        out.extend(cx.rng.randbytes(n as usize));
    }
    // The two dates' records, which the callbacks step over.
    for _ in 0..2 {
        header(&mut out, b"DATE", DATE_BLOCK);
        out.extend(cx.rng.randbytes(DATE_BLOCK as usize));
    }
    out.extend(cx.rng.randbytes(SLACK as usize));
    let a = cx.lay.place(cx.rng, out.len() as i64, 0)?;
    cx.st.write(a, &out);
    Ok(Val::Int(a))
}

/// The count of continents: none, one, a few or many, as a map has them.
const COUNT_EDGES: [i64; 4] = [0, 1, 3, 40];

/// The history: its turns for the write and the size, and their players.
struct HistoryWorld {
    points: bool,
}

/// A turn's players: those in the game but the barbarians, `count` of them, by index.
fn turn_players(rng: &mut Random, count: i64) -> Vec<i64> {
    let mut players: Vec<i64> = rng.sample(&(1..32).collect::<Vec<i64>>(), count as usize);
    players.sort_unstable();
    players
}

/// A turn's record after its header: its arrays of `count` dwords, the victory points' in a
/// game of them.
fn turn_arrays(rng: &mut Random, players: &[i64], points: bool) -> [Vec<u8>; 5] {
    let n = players.len();
    let mut arrays: [Vec<u8>; 5] = Default::default();
    arrays[0] = players.iter().flat_map(|p| d(*p)).collect();
    for (k, most) in [(1, 64), (2, 3000), (3, 30000), (4, 2000)] {
        if k == 4 && !points {
            continue;
        }
        arrays[k] = (0..n).flat_map(|_| d(rng.randrange_to(most))).collect();
    }
    arrays
}

/// The edge cases of the history's turns: (turns, players, victory points).
const HISTORY_EDGES: [(i64, i64, bool); 6] = [(0, 1, false), (1, 1, false), (1, 1, true), (3, 7, false), (3, 7, true), (2, 31, true)];

fn history_choices(rng: &mut Random, edge: Option<usize>) -> (i64, i64, bool) {
    match edge {
        Some(e) => HISTORY_EDGES[e],
        None => (rng.randrange_to(5), rng.choice(&[1, 2, 3, 7, 15, 31]), rng.random() < 0.5),
    }
}

/// A turn's turn and year: the first turn's of a game started in 4000 BC, or later.
fn turn_date(rng: &mut Random) -> (i64, i64) {
    let turn = rng.randrange_to(541);
    (turn, rng.choice(&[-4000, -3950, -1000, 1, 1500, 1850, 2050]))
}

fn history_value(cx: &mut Cx, edge: Option<usize>) -> Result<Val, GenError> {
    // The read allocates the turns and their arrays unchecked.
    cx.ctx.allocations_hold = true;
    let read = cx.ctx.function == "history_read";
    let (turns, count, points) = history_choices(cx.rng, edge);
    let flags: Vec<i64> = FLAGS.iter().copied().filter(|f| (f & POINT_GAMES != 0) == points).collect();
    let flags = cx.rng.choice(&flags);
    let game = cx.places["game"];
    cx.st.write32(game + GAME_FLAGS, flags);
    let history = cx.places["history"];
    let mut data = Sparse::new(HISTORY_SIZE);
    data.put(IO_FOURCC, b"HIST");
    if read {
        // As the history's clear leaves it.
        for at in [HISTORY_TURN_COUNT, HISTORY_PLAYERS, HISTORY_FIRST, HISTORY_LAST] {
            data.put_u32(at, 0);
        }
        cx.ctx.set(HistoryWorld { points });
        cx.ctx.set(HistoryTurns(turns, count));
        cx.st.write_sparse(history, &data);
        return Ok(Val::Int(history));
    }
    let vtable = cx.places["history_turn_vtable"];
    let mut addrs = Vec::new();
    for _ in 0..turns {
        addrs.push(cx.lay.place(cx.rng, TURN_SIZE as i64, 0)?);
    }
    let mut bits = 0;
    for (i, t) in addrs.iter().enumerate() {
        let players = turn_players(cx.rng, count);
        for p in &players {
            bits |= 1 << p;
        }
        let arrays = turn_arrays(cx.rng, &players, points);
        let (turn, year) = turn_date(cx.rng);
        let mut turn_data = Sparse::new(TURN_SIZE);
        turn_data.put_u32(0, vtable);
        turn_data.put_u32(4, addrs.get(i + 1).copied().unwrap_or(0));
        turn_data.put_u32(8, turn);
        turn_data.put_u32(0xC, year);
        turn_data.put_u32(0x10, count);
        for (k, bytes) in arrays.iter().enumerate() {
            let a = if bytes.is_empty() {
                0
            } else {
                let a = cx.lay.place(cx.rng, bytes.len() as i64, 0)?;
                cx.st.write(a, bytes);
                a
            };
            turn_data.put_u32(0x14 + 4 * k, a);
        }
        cx.st.write_sparse(*t, &turn_data);
    }
    data.put_u32(HISTORY_TURN_COUNT, turns);
    data.put_u32(HISTORY_PLAYERS, bits);
    data.put_u32(HISTORY_FIRST, addrs.first().copied().unwrap_or(0));
    data.put_u32(HISTORY_LAST, addrs.last().copied().unwrap_or(0));
    cx.st.write_sparse(history, &data);
    cx.ctx.set(HistoryWorld { points });
    cx.ctx.set(HistoryTurns(turns, count));
    Ok(Val::Int(history))
}

/// The history kind's turns and players, for the bytes after it.
#[derive(Clone, Copy)]
struct HistoryTurns(i64, i64);

fn history_bytes(cx: &mut Cx) -> Result<Val, GenError> {
    let points = cx.ctx.get::<HistoryWorld>().expect("history-record-bytes needs a history-record before it").points;
    let HistoryTurns(turns, count) = *cx.ctx.get::<HistoryTurns>().unwrap();
    let arrays = if points { 5 } else { 4 };
    if cx.ctx.function != "history_read" {
        let room = 0xC + turns * (0xC + 4 * arrays * count) + SLACK;
        return Ok(Val::Int(cx.lay.place(cx.rng, room, 0)?));
    }
    let mut out = Vec::new();
    header(&mut out, b"HIST", turns);
    let mut bits = 0i64;
    let mut body = Vec::new();
    for _ in 0..turns {
        let players = turn_players(cx.rng, count);
        for p in &players {
            bits |= 1 << p;
        }
        let (turn, year) = turn_date(cx.rng);
        body.extend(d(turn));
        body.extend(d(year));
        body.extend(d(count));
        for a in turn_arrays(cx.rng, &players, points) {
            body.extend(a);
        }
    }
    out.extend(d(bits));
    out.extend(body);
    out.extend(cx.rng.randbytes(SLACK as usize));
    let a = cx.lay.place(cx.rng, out.len() as i64, 0)?;
    cx.st.write(a, &out);
    Ok(Val::Int(a))
}

fn history_turn_value(cx: &mut Cx, edge: Option<usize>) -> Result<Val, GenError> {
    let mut turn_data = Sparse::new(TURN_SIZE);
    turn_data.put_u32(0, cx.places["history_turn_vtable"]);
    let present = match edge {
        Some(0) => 0usize,
        Some(1) => 4,
        Some(_) => 5,
        None => cx.rng.choice(&[0, 4, 5]) as usize,
    };
    for k in 0..5 {
        let a = if k < present { cx.lay.place(cx.rng, 16, 0)? } else { 0 };
        turn_data.put_u32(0x14 + 4 * k, a);
    }
    let at = cx.lay.place(cx.rng, TURN_SIZE as i64, 0)?;
    cx.st.write_sparse(at, &turn_data);
    Ok(Val::Int(at))
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    match k.base {
        "game-record" => game_value(cx, edge),
        "game-record-bytes" => game_bytes(cx),
        "game-kinds" => kinds_value(cx),
        "game-record-count" => Ok(Val::Int(match edge {
            Some(e) => COUNT_EDGES[e],
            None => cx.rng.randrange_to(65),
        })),
        "history-record" => history_value(cx, edge),
        "history-turn" => history_turn_value(cx, edge),
        "plague-record" => plague_value(cx, edge),
        "plague-record-bytes" => plague_bytes(cx),
        _ => history_bytes(cx),
    }
}

pub fn module() -> Module {
    Module {
        name: "game_record",
        kinds: vec![
            KindDecl::new("game-record", EDGES.len() as i64).guests(VTABLE),
            KindDecl::new("game-record-bytes", 1),
            KindDecl::new("game-kinds", 1),
            KindDecl::new("game-record-count", COUNT_EDGES.len() as i64),
            KindDecl::new("history-record", HISTORY_EDGES.len() as i64),
            KindDecl::new("history-turn", 3),
            KindDecl::new("history-record-bytes", 1),
            KindDecl::new("plague-record", PLAGUE_EDGES.len() as i64).guests(VTABLE),
            KindDecl::new("plague-record-bytes", 1),
        ],
        // The objects first: the bytes are made for them.
        looping: Some(Loop::Order(&[
            "game-record",
            "game-record-bytes",
            "game-kinds",
            "game-record-count",
            "history-record",
            "history-turn",
            "history-record-bytes",
            "plague-record",
            "plague-record-bytes",
        ])),
        value: Some(value),
        ..Module::default()
    }
}
