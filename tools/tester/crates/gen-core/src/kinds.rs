//! gen_overrides.parse_kind and parse_args: what overrides.toml's argument
//! kinds mean, and the edge values of the numeric ones.

use crate::owners::KIND_OWNERS;
use crate::registry::Registry;
use civ3_gen::args::{Kind, Where};
use civ3_gen::harness::M32;
use civ3_gen_stubs::tables::Tables;
use civ3_gen_stubs::consts::PTD_SIZE;
use civ3_gen_world::{formats, objects};
use std::sync::OnceLock;

pub use civ3_gen_stubs::consts::INT32_EDGES;
pub const INDEX_EDGES: [i64; 5] = [0, 1, 31, 32, 0x7FF];
// neighbor_offset's: around the start of the first rings, (2r - 1)^2, and the
// largest whose ring the original finds, 46339^2 - 1: at 46341 its square
// overflows, and it never finds one above n.
pub const NEIGHBOR_INDEX_EDGES: [i64; 18] = [0x80000000, M32, 0, 1, 2, 7, 8, 9, 10, 23, 24, 25, 26, 48, 49, 50, 0x7FF, 46339 * 46339 - 1];
pub const ID_LIST_LASTS: [i64; 4] = [M32, 0, 7, 15];
pub const LIST_ID_EDGES: [i64; 9] = [0x80000000, M32, 0, 1, 7, 8, 15, 16, 0x7FFFFFFF];
// Arrays (qsort's): none, one element, around qsort's cutoff of 8 below which
// it sorts by insertion, and more; elements of any size.
pub const ELEMENTS_EDGES: [i64; 8] = [0, 1, 2, 3, 7, 8, 9, 40];
// An element's size, as every caller passes a constant one: the vector
// iterators' 862 calls 8 to 13528 (EH_SIZES), qsort's 4 or 8 (QSORT_SIZES;
// shortsort and swap take qsort's).
pub const EH_SIZES: [i64; 32] = [
    8, 16, 20, 24, 28, 32, 40, 44, 64, 68, 72, 108, 124, 132, 176, 240, 292, 300, 312, 368, 488, 696, 1596, 1684, 1748, 1756, 2420, 5056, 8420, 13504,
    13508, 13528,
];
pub const QSORT_SIZES: [i64; 2] = [4, 8];
pub const FGETS_COUNTS: [i64; 2] = [260, 511];
pub const ELEMENT_SIZE_EDGES: [i64; 7] = [8, 16, 24, 72, 312, 1596, 13528];
// rand_int's limits: of its low word only, so 0x10000 is 0 (66 of its 259
// callers pass a computed count or sum, which nothing bounds to a word; the
// random ones above a word go to 0x3ffff, a few high words being enough);
// 0xFFFE with the step's 0x4001 gives a product just below 32769, which
// 24-bit precision rounds up to it.
pub const LIMIT_EDGES: [i64; 8] = [1, 2, 0x7FFF, 0x8000, 0xFFFE, 0xFFFF, 0x10000, 0x10001];
// The rounding controls: to nearest, down, up and towards zero.
pub const ROUNDING_EDGES: [i64; 4] = [0, 1, 2, 3];
// The game's random number generator: the step, and states whose next step
// gives each of its edge results, 0, 1, 0x4001 and 0x7FFF (with and without the
// state's top bit), with 0 and 0xFFFFFFFF.
pub const RANDOM_MULTIPLIER: i64 = 0x41C64E6D;
pub const RANDOM_INCREMENT: i64 = 0x3039;
pub const ONEXIT_EDGES: [i64; 7] = [0, 1, 2, 31, 32, 33, 40];
pub const ENUM_MAX: i64 = 0x100;
pub const TABLE_MAX: i64 = 0x400;
pub const IMAGE_MAX: i64 = 0x1000;
pub const VTABLE_MAX: i64 = 0x1000;
pub const BUFFER_MAX: i64 = 0x1000;
pub const ARRAY_MAX: i64 = 0x3000;
pub const BLOCK_SIZE: i64 = 0x20;
pub const MAP_STATES_MAX: i64 = 2048;

fn modular_inverse(a: i64) -> i64 {
    // Newton's: each step doubles the bits that are right.
    let mut x = a as u32;
    for _ in 0..5 {
        x = x.wrapping_mul(2u32.wrapping_sub((a as u32).wrapping_mul(x)));
    }
    x as i64
}

pub fn random_state_edges() -> &'static [i64] {
    static T: OnceLock<Vec<i64>> = OnceLock::new();
    T.get_or_init(|| {
        let inv = modular_inverse(RANDOM_MULTIPLIER);
        let mut out = vec![1, M32];
        for n in [0x00000000i64, 0x80010000, 0x40010000, 0x7FFF0000, 0xFFFFFFFF] {
            out.push(((n - RANDOM_INCREMENT) as u32 as i64).wrapping_mul(inv) & M32);
        }
        out
    })
}

// A character as the game's callers pass one: a byte of a text, unsigned (0 to
// 255) or sign-extended (-128 to -1, which a movsx of a byte above 0x7f gives),
// or EOF (-1).
pub fn char_edges() -> &'static [i64] {
    static T: OnceLock<Vec<i64>> = OnceLock::new();
    T.get_or_init(|| {
        let mut v: Vec<i64> = (0..0x100).collect();
        v.extend_from_slice(&[M32, 0xFFFFFF80, 0xFFFFFFC1, 0xFFFFFFE9, 0xFFFFFFFE]);
        v
    })
}

// Doubles, as their bits: zeros, halves (which rounding to nearest takes to the
// even neighbour), next to 1, the limits of int32 and uint32, the largest exact
// half and the integers around 2^53, the largest int64 a double holds and the
// smallest outside the range (2^63, and below -2^63), 2^64, denormals, the
// largest finite values, infinities, quiet NaNs of both signs (the negative one
// the x87's real indefinite) and a signalling NaN.
pub fn double_edges() -> &'static [i64] {
    static T: OnceLock<Vec<i64>> = OnceLock::new();
    T.get_or_init(|| {
        let p = |e: i32| 2f64.powi(e);
        let before = |v: f64| f64::from_bits(if v > 0.0 { v.to_bits() - 1 } else { v.to_bits() + 1 }); // towards 0
        let after_neg = |v: f64| f64::from_bits(v.to_bits() + 1); // away from 0, for a negative value
        let vals = [
            0.0,
            -0.0,
            0.5,
            -0.5,
            1.5,
            -1.5,
            2.5,
            -2.5,
            before(1.0),
            -before(1.0),
            1.0,
            -1.0,
            f64::from_bits(1f64.to_bits() + 1),
            p(31) - 0.5,
            p(31),
            -p(31),
            -p(31) - 1.0,
            p(32),
            -p(32),
            p(52) + 0.5,
            p(53),
            -p(53),
            p(53) + 2.0,
            before(p(63)),
            p(63),
            -p(63),
            after_neg(-p(63)),
            p(64),
            5e-324,
            -5e-324,
            2.225073858507201e-308,
            1.7976931348623157e308,
            -1.7976931348623157e308,
            f64::INFINITY,
            f64::NEG_INFINITY,
        ];
        let mut out: Vec<i64> = vals.iter().map(|v| v.to_bits() as i64).collect();
        out.extend_from_slice(&[0x7FF8000000000000, 0xFFF8000000000000u64 as i64, 0x7FF0000000000001]);
        out
    })
}

/// NUMERIC, with the module crates' too.
pub fn numeric_edges(reg: &Registry, base: &str) -> Option<&'static [i64]> {
    Some(match base {
        "int32" => &INT32_EDGES,
        "index" => &INDEX_EDGES,
        "elements" | "last-element" => &ELEMENTS_EDGES,
        "element-size" => &ELEMENT_SIZE_EDGES,
        "char" => char_edges(),
        "random-state" => random_state_edges(),
        "limit" => &LIMIT_EDGES,
        "double" => double_edges(),
        "rounding" => &ROUNDING_EDGES,
        "neighbor-index" => &NEIGHBOR_INDEX_EDGES,
        "list-id" => &LIST_ID_EDGES,
        "write-count" => &formats::WRITE_COUNT_EDGES,
        _ => return objects::file_numeric_edges(base).or_else(|| reg.numeric.get(base).map(|n| n.1)),
    })
}

/// Kind.edges: the edge values of a numeric kind, None for the others.
pub fn edges(reg: &Registry, k: &Kind) -> Option<Vec<i64>> {
    match k.base {
        // Its values, as whole dwords: the game's callers pass no other (a flag
        // that the code reads as a byte is a bool or a char).
        "enum" => Some((0..k.n).collect()),
        "records" => Some((0..=k.n).collect()),
        // Its ends, the values next to them and its middle.
        "span" | "player-id" => {
            let (lo, hi) = (k.values[0], k.values[1]);
            let mut vs = vec![lo, lo + 1, (lo + hi).div_euclid(2), hi - 1, hi];
            vs.sort_unstable();
            vs.dedup();
            Some(vs.into_iter().filter(|v| lo <= *v && *v <= hi).map(|v| v & M32).collect())
        }
        base => numeric_edges(reg, base).map(<[i64]>::to_vec),
    }
}

/// COMBINED_KINDS' entry.
pub fn combined(reg: &Registry, base: &str) -> Option<i64> {
    Some(match base {
        "map" => objects::MAP_EDGES.len() as i64,
        "map-world" => objects::WORLD_MAP_EDGES.len() as i64,
        "map-tiles" => objects::MAP_TILES_EDGES.len() as i64,
        "map-x" | "map-y" => 12,
        "tile-index" => 10,
        "arena" => objects::ARENA_EDGES.len() as i64,
        "arena-or-null" => objects::ARENA_EDGES.len() as i64 + 1,
        "arena-size" => 11,
        "dataio" => objects::DATAIO_EDGES.len() as i64,
        "dataio-record" => objects::RECORD_EDGES.len() as i64,
        "tile-io" => 2,
        "tile-records" => objects::TILE_RECORD_EDGES.len() as i64,
        "player" => civ3_gen_world::players::EDGES.len() as i64,
        "unit" => civ3_gen_world::world::UNIT_EDGES.len() as i64,
        "unit-record" => civ3_gen_world::world::UNIT_RECORD_EDGES.len() as i64,
        "city" => civ3_gen_world::cities::CITY_EDGES.len() as i64,
        "city-records" => civ3_gen_world::cities::CITY_RECORD_EDGES.len() as i64,
        _ => return reg.kinds.get(base).map(|(_, d)| d.edges),
    })
}

/// EDGES' entry: the edge cases gone through in turn.
pub fn edge_turns(base: &str) -> Option<i64> {
    Some(match base {
        "string" | "string-or-null" | "text-or-null" => 32,
        "count" | "buffer" => 8,
        "array" | "pointer" | "zeros" | "callback" | "callback-or-null" | "object" | "id-slots" | "tile" => 1,
        "element" => 5,
        "pointer-or-null" => 2,
        "io-buffer" => 4,
        "world-player" | "trade-city" => 3,
        "bool" | "history" => 2,
        "game" | "trade-net" | "continent" => 1,
        "onexit" => ONEXIT_EDGES.len() as i64,
        "id-list" => 2 * ID_LIST_LASTS.len() as i64,
        _ => return world_turns(base).or_else(|| format_turns(base)),
    })
}

/// formats.KINDS' entry.
pub fn format_turns(base: &str) -> Option<i64> {
    formats::KINDS.iter().find(|(b, _)| *b == base).map(|(_, n)| *n)
}

/// WORLD_KINDS' entry: the kinds that need the stdio world.
pub fn world_turns(base: &str) -> Option<i64> {
    Some(match base {
        "fh" | "path" | "prefs-default" => 6,
        "fh-in-table" | "flush-stream" | "find-handle" | "prefs-line" => 2,
        "stream" | "stream-index" | "filetime" | "prefs-setup" => 4,
        "write-stream" | "input-stream" | "find-data" | "prefs-text" => 1,
        "fopen-mode" => objects::FOPEN_MODES.len() as i64,
        "find-pattern" => 7,
        "prefs-key" => 5,
        _ => return None,
    })
}

/// DWORD_KINDS: kinds of one dword that need no other argument.
pub fn is_dword_kind(base: &str) -> bool {
    matches!(
        base,
        "int32" | "index" | "enum" | "records" | "player-id" | "span" | "count-out" | "char" | "one-of" | "pointer" | "pointer-or-null" | "zeros" | "callback"
            | "callback-or-null" | "object" | "id-slots" | "tile" | "rand-hit"
    ) || objects::file_numeric_edges(base).is_some()
}

pub fn intern(s: &str) -> &'static str {
    use std::collections::HashSet;
    use std::sync::Mutex;
    static ALL: OnceLock<Mutex<HashSet<&'static str>>> = OnceLock::new();
    let mut all = ALL.get_or_init(Default::default).lock().unwrap();
    if let Some(v) = all.get(s) {
        return v;
    }
    let v: &'static str = Box::leak(s.to_owned().into_boxed_str());
    all.insert(v);
    v
}

/// `int(v, 0)`.
pub fn parse_int(v: &str) -> i64 {
    let (neg, d) = match v.strip_prefix('-') {
        Some(d) => (true, d),
        None => (false, v),
    };
    let n = if let Some(h) = d.strip_prefix("0x").or_else(|| d.strip_prefix("0X")) {
        i64::from_str_radix(h, 16)
    } else {
        d.parse()
    }
    .unwrap_or_else(|_| panic!("not a number: {v}"));
    if neg { -n } else { n }
}

/// Why a kind can't be made: a config error is a panic, a module that isn't
/// ported is this.
#[derive(Debug, Clone)]
pub struct Waits(pub &'static str);

/// parse_kind: the kind `text` names. A kind of a module not yet ported is
/// `Err(Waits(module))`.
pub fn parse_kind(reg: &Registry, tables: &Tables, text: &str) -> Result<Kind, Waits> {
    let text: &'static str = intern(text);
    let (base, param) = text.split_once(':').unwrap_or((text, ""));
    let base = intern(base);
    let k = |base: &'static str| Kind::new(text, base);
    let refuse = || -> ! { panic!("a kind the tester does not know: {text}") };
    if base == "buffer" && !param.is_empty() {
        let n = parse_int(param);
        if !(1..=BUFFER_MAX).contains(&n) {
            refuse();
        }
        return Ok(Kind { n, ..k(base) });
    }
    if matches!(base, "pointer" | "pointer-or-null" | "zeros") && !param.is_empty() {
        let (size, option) = param.split_once(':').unwrap_or((param, ""));
        let n = parse_int(size);
        if !(n > 0 && n <= ARRAY_MAX) || !matches!(option, "" | "whole") || (!option.is_empty() && base == "zeros") {
            refuse();
        }
        return Ok(Kind { n, whole: !option.is_empty(), ..k(base) });
    }
    if base == "onexit" && param.is_empty() {
        return Ok(Kind { guests: objects::FUNCTIONS.iter().map(|g| (*g, None)).collect(), ..k(base) });
    }
    if base == "count" && param == "reads" {
        return Ok(Kind { reads: true, ..k(base) });
    }
    // only-of: a one-of whose random states take no other value either (n).
    if matches!(base, "map-x" | "map-y" | "tile-index") && matches!(param, "off" | "none") {
        return Ok(Kind { n: if param == "off" { 1 } else { 2 }, ..k(base) });
    }
    // span:<lo>,<hi>: a number the game gives from lo to hi, both included.
    if base == "span" && !param.is_empty() {
        let (lo, hi) = param.split_once(',').unwrap();
        let (lo, hi) = (parse_int(lo), parse_int(hi));
        if !(-0x80000000 <= lo && lo <= hi && hi <= 0x7FFFFFFF) {
            refuse();
        }
        return Ok(Kind { values: vec![lo, hi], ..k(base) });
    }
    if matches!(base, "one-of" | "only-of") && !param.is_empty() {
        let values = param.split(',').map(|v| parse_int(v) & M32).collect();
        return Ok(Kind { values, n: (base == "only-of") as i64, ..k("one-of") });
    }
    // A map of tiles without callbacks for its tiles has its own vtable's lookup
    // all the same.
    if base == "map-tiles" && param.is_empty() {
        return Ok(Kind { guests: vec![("map_record", None)], ..k(base) });
    }
    if base == "map-world" && param.is_empty() {
        let guests = [
            "tile_overlays",
            "tile_terrain_type",
            "tile_has_building_guest",
            "tile_city_owner_guest",
            "tile_building_owner_guest",
            "thiscall4",
            "thiscall1",
            "thiscall0",
            "tile_set_terrain",
            "tile_terrain_rule",
        ];
        return Ok(Kind { guests: guests.iter().map(|g| (*g, None)).collect(), ..k(base) });
    }
    if let Some((m, d)) = reg.kinds.get(base) {
        if d.param || param.is_empty() {
            let guests = reg.modules[*m].kind_guests.map_or_else(|| d.guests.to_vec(), |f| f(text));
            return Ok(Kind { guests, ..k(base) });
        }
    }
    if base == "tile-io" && param.is_empty() {
        return Ok(Kind { guests: objects::TILE_IO_GUESTS.iter().map(|(g, o)| (*g, Some(*o))).collect(), ..k(base) });
    }
    if base == "player" && param.is_empty() {
        return Ok(Kind { guests: civ3_gen_world::players::GUESTS.iter().map(|(g, o)| (*g, Some(*o))).collect(), ..k(base) });
    }
    if matches!(base, "player-buffer" | "player-records" | "player-count") && param.is_empty() {
        return Ok(k(base));
    }
    if base == "unit" && param.is_empty() {
        return Ok(Kind { guests: objects::UNIT_GUESTS.iter().map(|(g, o)| (*g, Some(*o))).collect(), ..k(base) });
    }
    if base == "city" && param.is_empty() {
        return Ok(Kind { guests: objects::CITY_GUESTS.iter().map(|(g, o)| (*g, Some(*o))).collect(), ..k(base) });
    }
    if let Some(m) = owner_of(base).filter(|_| !reg.numeric.contains_key(base)) {
        return Err(Waits(m));
    }
    if combined(reg, base).is_some() && param.is_empty() {
        return Ok(k(base));
    }
    let numeric = numeric_edges(reg, base).is_some();
    if numeric || edge_turns(base).is_some() && !matches!(base, "callback" | "callback-or-null" | "object" | "id-slots" | "tile") {
        if !param.is_empty() {
            refuse();
        }
        return Ok(k(base));
    }
    if base == "rand-hit" {
        let n = parse_int(param);
        if !(1..=0x8000).contains(&n) {
            refuse();
        }
        return Ok(Kind { n, ..k(base) });
    }
    if base == "player-id" && param.is_empty() {
        return Ok(Kind { values: vec![0, 31], ..k(base) });
    }
    if matches!(base, "enum" | "records") {
        let n = parse_int(param);
        if !(1..=ENUM_MAX).contains(&n) {
            refuse();
        }
        return Ok(Kind { n, ..k(base) });
    }
    if matches!(base, "callback" | "callback-or-null") {
        if !tables.callbacks.contains(&param.to_owned()) {
            return callback_waits(param);
        }
        return Ok(Kind { guests: vec![(intern(param), None)], ..k(base) });
    }
    if base == "tile" && param.is_empty() {
        return Ok(k(base));
    }
    if matches!(base, "object" | "vtable" | "id-slots" | "tile" | "map-tiles") {
        let mut guests: Vec<(&'static str, Option<i64>)> = Vec::new();
        let mut n = 0;
        let mut rest = param;
        let (size, colon) = param.split_once(':').map_or((param, false), |(s, _)| (s, true));
        if base == "object" && colon || base == "id-slots" {
            n = parse_int(size);
            rest = param.split_once(':').map_or("", |(_, r)| r);
            if !(4..=ARRAY_MAX).contains(&n) {
                refuse();
            }
        }
        if !rest.is_empty() || base != "id-slots" {
            for slot in rest.split(',') {
                let (g, off) = slot.split_once('@').unwrap_or_else(|| refuse());
                let o = parse_int(off);
                if !(0..VTABLE_MAX).contains(&o) || o % 4 != 0 || guests.iter().any(|(_, x)| *x == Some(o)) {
                    refuse();
                }
                if !tables.callbacks.contains(&g.to_owned()) {
                    return callback_waits(g);
                }
                guests.push((intern(g), Some(o)));
            }
        }
        // A map of tiles has its own vtable's lookup too.
        if base == "map-tiles" {
            guests.push(("map_record", None));
        }
        return Ok(Kind { guests, n, ..k(base) });
    }
    if base == "table" {
        let (n, entry) = param.split_once(':').unwrap_or_else(|| refuse());
        let n = parse_int(n);
        let entry = parse_kind(reg, tables, entry)?;
        if !(1..=TABLE_MAX).contains(&n) || !is_dword_kind(entry.base) {
            refuse();
        }
        return Ok(Kind { n, entry: Some(Box::new(entry)), ..k(base) });
    }
    if matches!(base, "stdio-world" | "cfltcvt-table" | "count-out") && param.is_empty() {
        return Ok(k(base));
    }
    if base == "image" {
        if param.is_empty() {
            return Ok(Kind { span: None, ..k(base) });
        }
        if param == "strings" {
            return Ok(Kind { span: None, strings: true, ..k(base) });
        }
        let (lo, hi) = param.split_once(':').unwrap_or_else(|| refuse());
        let span = (parse_int(lo), parse_int(hi));
        if !(0 < span.1 - span.0 && span.1 - span.0 <= IMAGE_MAX) {
            refuse();
        }
        return Ok(Kind { span: Some(span), ..k(base) });
    }
    refuse()
}

/// A callback that core has no body of: its module's, or a mistake in the toml.
fn callback_waits(name: &str) -> Result<Kind, Waits> {
    match civ3_gen_stubs::owners::callback(name) {
        "gen_overrides" => panic!("no callback {name}"),
        m => Err(Waits(m)),
    }
}

/// The Python module of a kind no registered module has.
fn owner_of(base: &str) -> Option<&'static str> {
    KIND_OWNERS.iter().find(|(k, _)| *k == base).map(|(_, m)| *m)
}

/// parse_args: (where, kind) per argument, global and thread field an override
/// sets, with its validations.
pub fn parse_args(
    reg: &Registry,
    tables: &Tables,
    ov: &civ3_gen_config::overrides::Override,
    path: &str,
    globals_at: &std::collections::HashMap<String, i64>,
) -> Result<Vec<(Where, Kind)>, Waits> {
    let mut out: Vec<(Where, String)> = Vec::new();
    const X87_ARGS: [&str; 2] = ["st0", "cw"];
    for a in &ov.args {
        let (reg_, kind) = a.rsplit_once('=').unwrap_or(("", a));
        if !reg_.is_empty() && !matches!(reg_, "edx:eax" | "eax" | "ecx" | "edx") && !X87_ARGS.contains(&reg_) {
            panic!("{path}: [{}] has an argument {a:?} the tester does not know", ov.name);
        }
        // A double can be a stack argument too.
        if reg_ == "st0" && kind != "double" || reg_ == "cw" && kind != "rounding" || kind == "rounding" && reg_ != "cw" || kind == "double" && !matches!(reg_, "" | "st0") {
            panic!("{path}: [{}] has an argument {a:?}: the x87 kinds are st0=double, cw=rounding, and a double on the stack", ov.name);
        }
        let w = if reg_.is_empty() { Where::Stack } else { Where::Reg(intern(reg_)) };
        out.push((w, kind.to_owned()));
    }
    for (g, kind) in &ov.globals {
        let (name, offset) = civ3_gen_config::overrides::global_field(path, &ov.name, g);
        out.push((Where::Global(globals_at[&name] + offset), kind.clone()));
    }
    for (off, kind) in &ov.thread {
        out.push((Where::Thread(*off), kind.clone()));
    }
    let mut parsed = Vec::with_capacity(out.len());
    for (w, text) in out {
        let k = parse_kind(reg, tables, &text)?;
        // Tables and the image's data are globals' own; thread fields are dwords.
        if matches!(k.base, "table" | "image" | "stdio-world" | "onexit" | "cfltcvt-table" | "vtable") && !matches!(w, Where::Global(_)) {
            panic!("{path}: [{}] has the kind {text:?}, which only a global can have", ov.name);
        }
        if let Where::Thread(off) = w {
            if !is_dword_kind(k.base) && k.base != "string" {
                panic!("{path}: [{}] has the kind {text:?}, which a thread field cannot have", ov.name);
            }
            if !(0..=PTD_SIZE - 4).contains(&off) || off % 4 != 0 {
                panic!("{path}: [{}] sets thread field {off:#x}, not a dword of the block", ov.name);
            }
        }
        parsed.push((w, k));
    }
    let count = |b: &str| parsed.iter().filter(|(_, k)| k.base == b).count();
    let n = &ov.name;
    let counts = count("elements") + count("last-element");
    if count("array") != 0 && (count("element-size") != 1 || counts > 1) {
        panic!("{path}: [{n}] has an array, which needs one element-size argument and at most one elements or last-element");
    }
    if count("array") > 1 || count("array") == 0 && counts != 0 {
        panic!("{path}: [{n}] has elements of an array, but not one array");
    }
    if count("element") != 0 && count("element-size") != 1 {
        panic!("{path}: [{n}] has elements, which need one element-size argument");
    }
    for r in X87_ARGS {
        if parsed.iter().filter(|(w, _)| *w == Where::Reg(r)).count() > 1 {
            panic!("{path}: [{n}] has an x87 argument twice");
        }
    }
    let maps = count("map") + count("map-world") + count("map-tiles");
    if maps > 1 || maps == 0 && (count("map-x") + count("map-y") + count("tile-index")) != 0 {
        panic!("{path}: [{n}] has coordinates or maps, which need one map");
    }
    let arenas = count("arena") + count("arena-or-null");
    if arenas > 1 || count("arena-size") != 0 && arenas == 0 {
        panic!("{path}: [{n}] has arena sizes or arenas, which need one arena");
    }
    let not_arg = |w: &Where| !matches!(w, Where::Stack | Where::Reg("ecx"));
    if parsed.iter().any(|(w, k)| matches!(k.base, "arena" | "arena-or-null" | "arena-size") && not_arg(w)) {
        panic!("{path}: [{n}] has an arena or its size elsewhere than in an argument");
    }
    if count("dataio") > 1 || count("dataio-record") != 0 && count("dataio") == 0 {
        panic!("{path}: [{n}] has DataIO records or objects, which need one DataIO object");
    }
    if parsed.iter().any(|(w, k)| matches!(k.base, "dataio" | "dataio-record") && not_arg(w)) {
        panic!("{path}: [{n}] has a DataIO object or record elsewhere than in an argument");
    }
    if count("player") > 1 || (count("player-buffer") + count("player-records")) != 0 && count("player") == 0 {
        panic!("{path}: [{n}] has a player's buffer or records, which need one player");
    }
    if parsed.iter().any(|(w, k)| matches!(k.base, "player-count" | "player") && (k.base == "player-count") != matches!(w, Where::Global(_))) {
        panic!("{path}: [{n}] has a player in a global or a player-count in an argument");
    }
    for (one, many, what) in [("tile-io", "tile-records", "a tile or its records"), ("unit", "unit-record", "a unit or its records"), ("city", "city-records", "a city or its records")] {
        if count(one) > 1 || count(many) != 0 && count(one) == 0 {
            panic!("{path}: [{n}] has {what} without its object");
        }
        if parsed.iter().any(|(w, k)| (k.base == one || k.base == many) && matches!(w, Where::Global(_))) {
            panic!("{path}: [{n}] has {what} in a global");
        }
    }
    Ok(parsed)
}
