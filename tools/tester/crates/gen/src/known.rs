//! Where the recompiled code differs from the CPU by design, and
//! exactly how much, as the driver's spec lines say it.

use crate::harness::*;
use crate::regex::Regex;
use crate::state::signed_hex;
use std::collections::HashMap;
use std::sync::OnceLock;

mod table;

pub use table::{ALSO, KNOWN};

pub const REGS: i64 = 1;
pub const MEM: i64 = 2;
pub const STATUS: i64 = 4;
pub const ST: i64 = 8;
pub const X87CTL: i64 = 16;
pub const FP_RANGE: i64 = 32;

/// A tolerance mode's number (crates/engine/src/spec.rs, `Tol`).
pub fn mode(name: &str) -> i64 {
    match name {
        "nearest" => 0,
        "ulps" => 1,
        "trig" => 2,
        "tan" => 3,
        "unit" => 4,
        "range" => 5,
        "any" => 6,
        _ => panic!("no tolerance mode {name}"),
    }
}

pub struct Tol {
    pub st: i64,
    pub mode: &'static str,
    pub ulps: i64,
}

pub struct Call {
    pub stub: &'static str,
    pub this: Option<&'static str>,
    pub args: &'static [i64],
}

/// A Range's base: 0, a register's value in the state, the dword at an
/// address after the original's run, the dword at a register's value plus an
/// offset after it, or any object whose vtable is a named global's place.
pub enum Base {
    Zero,
    Reg(&'static str),
    At(i64),
    Field(&'static str, i64),
    Vtable(&'static str),
    /// Every object of a game global's id list (id_list.h) as the reference's run left it,
    /// from the list-item base its slots hold: (global, the base's offset in the objects).
    Items(&'static str, i64),
    /// Every element of an MSVC 6 vector (its first at 4 and its last at 8) as the reference's
    /// run left it, the vector a game global or a register's object: (global or register, the
    /// element's size).
    Elements(&'static str, i64),
    /// The same of a vector that is a field of a register's object: (register, the vector's
    /// offset in the object, the element's size).
    FieldElements(&'static str, i64, i64),
}

pub struct Range {
    pub base: Base,
    pub offset: i64,
    pub size: i64,
}

pub struct Ran {
    pub all: &'static [i64],
    pub none: &'static [i64],
    pub starts: &'static [i64],
}

pub enum InitialBase {
    Reg(&'static str),
    Field(&'static str, i64),
}

/// A dword of a named global's, from `lo` to `hi` (unsigned) in the state.
pub struct Within {
    pub global: &'static str,
    pub lo: i64,
    pub hi: i64,
}

pub struct InitialBytes {
    pub base: InitialBase,
    pub data: &'static [u8],
    pub offset: i64,
}

pub struct Allow {
    pub kinds: i64,
    pub fsw: i64,
    pub st: &'static [Tol],
    pub mem: &'static [(i64, i64)],
    pub calls: &'static [Call],
    pub regs: &'static [&'static str],
    /// Bits of a general register that may differ: (register, bits).
    pub reg_bits: &'static [(&'static str, i64)],
    pub ranges: &'static [Range],
    pub stub_traces: bool,
    pub when: &'static [Ran],
    pub initial: &'static [InitialBytes],
    pub within: &'static [Within],
    pub known_fill: bool,
    /// A path-only departure must also name the original's exact output stores.
    pub fill_stores: &'static [i64],
}

pub const NONE: Allow = Allow {
    kinds: 0,
    fsw: 0,
    st: &[],
    mem: &[],
    calls: &[],
    regs: &[],
    reg_bits: &[],
    ranges: &[],
    stub_traces: false,
    when: &[],
    initial: &[],
    within: &[],
    known_fill: false,
    fill_stores: &[],
};

/// Counts are a regression signal only where the outcome is independent of
/// bytes the original never set. Such bytes can equal the rewrite's value by
/// accident; the entry's path and output checks still apply to every state.
pub enum Count {
    Recorded(i64),
    Unset { recorded: i64, why: &'static str },
}

impl Count {
    pub fn mismatch(&self, actual: i64, filtered: bool) -> bool {
        match self {
            Self::Recorded(n) => actual > *n || actual == 0 && *n != 0 && !filtered,
            Self::Unset { .. } => false,
        }
    }

    pub fn recorded(&self) -> i64 {
        match self {
            Self::Recorded(n) | Self::Unset { recorded: n, .. } => *n,
        }
    }
}

pub struct Known {
    pub pattern: &'static str,
    pub reason: &'static str,
    pub allow: Allow,
    pub states: Count,
}

#[cfg(test)]
mod count_tests {
    use super::Count;

    #[test]
    fn only_unset_outcomes_have_variable_counts() {
        let fixed = Count::Recorded(5);
        assert!(fixed.mismatch(6, false));
        assert!(fixed.mismatch(0, false));
        assert!(!fixed.mismatch(3, false));
        assert!(!fixed.mismatch(0, true));
        let unset = Count::Unset { recorded: 5, why: "a synthetic unset local may equal the replacement" };
        assert!(!unset.mismatch(6, false));
        assert!(!unset.mismatch(0, false));
    }
}

fn compiled() -> &'static [Regex] {
    static ALL: OnceLock<Vec<Regex>> = OnceLock::new();
    ALL.get_or_init(|| KNOWN.iter().map(|k| Regex::new(k.pattern)).collect())
}

/// The known difference a test may show: the first entry that matches
/// "<group> | <desc>".
pub fn match_(group: &str, desc: &str) -> Option<&'static Known> {
    let s = format!("{group} | {desc}");
    compiled().iter().position(|r| r.search(&s)).map(|k| &KNOWN[k])
}

/// The known differences that hold alongside the test's own entry (ALSO): every one that matches
/// "<group> | <desc>", each where its own conditions hold.
pub fn also(group: &str, desc: &str) -> Vec<&'static Known> {
    static ALL: OnceLock<Vec<Regex>> = OnceLock::new();
    let all = ALL.get_or_init(|| ALSO.iter().map(|k| Regex::new(k.pattern)).collect());
    let s = format!("{group} | {desc}");
    all.iter().zip(ALSO).filter(|(r, _)| r.search(&s)).map(|(_, k)| k).collect()
}

/// An ALSO entry allows memory ranges where its conditions hold, and nothing else: the driver adds
/// its ranges to those of the test's own entry (or to none) in the states where they hold.
pub fn validate_also(a: &Allow) {
    let only_ranges = a.kinds == 0 && a.fsw == 0 && a.st.is_empty() && a.mem.is_empty() && a.calls.is_empty() && a.regs.is_empty()
        && a.reg_bits.is_empty() && !a.stub_traces && a.initial.is_empty() && a.within.is_empty() && !a.known_fill
        && a.fill_stores.is_empty();
    assert!(only_ranges && !a.ranges.is_empty(), "an ALSO entry allows memory ranges where its conditions hold, and nothing else");
}

/// An ALSO entry's spec lines: "g", then its ranges' and conditions' lines, each with a "g" before it.
pub fn guard_lines(a: &Allow, places: &HashMap<String, i64>, copies: &[Snip]) -> Vec<String> {
    validate_also(a);
    if !also_possible(a, copies) {
        return Vec::new();
    }
    let mut out = vec!["g".to_owned()];
    let ranges = spec_lines(&Allow { when: &[], ..*a }, places, copies);
    out.extend(ranges.into_iter().filter(|l| l.starts_with("m ")).map(|l| format!("g{l}")));
    for r in a.when.iter().filter(|r| ran_possible(r, copies)) {
        for (all, starts, none) in ran_choices(r, copies) {
            let words: Vec<String> = all.iter().map(|x| format!("{x:x}")).chain(starts.iter().map(|x| format!("={x:x}"))).collect();
            let none: Vec<String> = none.iter().map(|x| format!("{x:x}")).collect();
            out.push(format!("gc {} / {}", words.join(" "), none.join(" ")));
        }
    }
    out
}

fn reg_index(name: &str) -> usize {
    REG_NAMES.iter().position(|r| *r == name).unwrap_or_else(|| panic!("no register {name}"))
}

// The overrides suite's call log and stub results, in the data region's fixed slots.
pub const LOG_COUNT: i64 = DATA + 0x20;
pub const LOG_END: i64 = DATA + 0x2C;
const RESULTS: i64 = DATA + 0x30;
pub const LOG_SIZE: i64 = 0x400;
const UNITS_COUNTED: i64 = DATA + 0x130;

/// What a game function's stubs leave of the calls they took: (whether `at` holds a
/// pointer to the base rather than being it, at, offset, size).
pub fn stub_trace_ranges() -> [(bool, i64, i64, i64); 4] {
    [(false, 0, LOG_COUNT, 0xC), (true, LOG_END, -LOG_SIZE, LOG_SIZE), (false, 0, RESULTS, 4), (false, 0, UNITS_COUNTED, 4)]
}

/// The words a call of a stub leaves in the log: the stub's tag, ecx, the arguments.
pub fn call_words(c: &Call, places: &HashMap<String, i64>) -> Vec<i64> {
    let mut words = vec![crc32(c.stub.as_bytes()) as i64];
    if let Some(this) = c.this {
        words.push(places[this]);
    }
    words.extend_from_slice(c.args);
    words.iter().map(|w| w & M32).collect()
}

/// Whether the test's code has a copy of each address a precondition needs run: one without can hold in no state.
pub fn ran_possible(r: &Ran, copies: &[Snip]) -> bool {
    r.all.iter().chain(r.starts.iter()).all(|g| {
        copies.iter().any(|s| s.copy_of.is_some_and(|(lo, _, size)| lo <= *g && *g < lo + size))
    })
}

/// An ALSO entry that can hold in the test: one of its preconditions possible in its code, or none needed.
pub fn also_possible(a: &Allow, copies: &[Snip]) -> bool {
    a.when.is_empty() || a.when.iter().any(|r| ran_possible(r, copies))
}

/// A precondition in the test's code: any copy may be the one the state runs, so one
/// alternative for each: (all, starts, none), the last position turning fastest.
pub fn ran_choices(r: &Ran, copies: &[Snip]) -> Vec<(Vec<i64>, Vec<i64>, Vec<i64>)> {
    let code = |game: i64| -> Vec<i64> {
        copies
            .iter()
            .filter_map(|s| {
                let (lo, entry_off, size) = s.copy_of.unwrap();
                (lo <= game && game < lo + size).then(|| s.entry() - entry_off + game - lo)
            })
            .collect()
    };
    let need: Vec<Vec<i64>> = r.all.iter().chain(r.starts.iter()).map(|g| code(*g)).collect();
    // A precondition whose code the test has no copy of holds in no state; a
    // ruled-out address without a copy never runs.
    if need.iter().any(Vec::is_empty) {
        panic!("no copy of an address of a precondition in the test's code");
    }
    let none: Vec<i64> = r.none.iter().flat_map(|g| code(*g)).collect();
    let mut out = Vec::new();
    let mut pick = vec![0usize; need.len()];
    loop {
        let chosen: Vec<i64> = pick.iter().enumerate().map(|(k, p)| need[k][*p]).collect();
        let (all, starts) = chosen.split_at(r.all.len());
        out.push((all.to_vec(), starts.to_vec(), none.clone()));
        // The last position turns fastest.
        let mut at = pick.len();
        loop {
            if at == 0 {
                break;
            }
            at -= 1;
            pick[at] += 1;
            if pick[at] < need[at].len() {
                break;
            }
            pick[at] = 0;
        }
        if pick.iter().all(|p| *p == 0) {
            break;
        }
    }
    out
}

/// `zlib.crc32`.
pub fn crc32(data: &[u8]) -> u32 {
    let mut c = !0u32;
    for b in data {
        c ^= *b as u32;
        for _ in 0..8 {
            c = if c & 1 != 0 { 0xEDB88320 ^ (c >> 1) } else { c >> 1 };
        }
    }
    !c
}

/// Check the same fill boundary for both typed tests and replay specs.
pub fn validate_fill(a: &Allow) {
    assert!(a.fill_stores.is_empty() || a.known_fill, "fill stores need known_fill");
    if a.known_fill {
        let stores = !a.fill_stores.is_empty() && a.when.iter().all(|r| !r.all.is_empty() && !r.none.is_empty());
        assert!(
            !a.when.is_empty() && a.when.iter().all(|r| !r.all.is_empty() || !r.starts.is_empty()) && a.kinds == 0 && a.fsw == 0 && a.st.is_empty() && a.mem.is_empty() && a.calls.is_empty(),
            "a known fill needs a positive path condition and only named register/range outputs"
        );
        assert!(
            stores || !a.ranges.iter().any(|r| matches!(r.base, Base::Vtable(_) | Base::Items(..) | Base::Elements(..) | Base::FieldElements(..))),
            "a known fill names exact output ranges, not every object of a class"
        );
        assert!(!stores || a.regs.is_empty() && a.reg_bits.is_empty(), "store-qualified fills allow only memory outputs");
    }
}

/// Every relocated instruction corresponding to an original address.
pub fn relocated(game: i64, copies: &[Snip]) -> impl Iterator<Item = i64> + '_ {
    copies.iter().filter_map(move |s| {
        let (lo, entry_off, size) = s.copy_of.unwrap();
        (lo <= game && game < lo + size).then(|| s.entry() - entry_off + game - lo)
    })
}

/// The driver's spec lines, with globals and instruction addresses relocated.
pub fn spec_lines(a: &Allow, places: &HashMap<String, i64>, copies: &[Snip]) -> Vec<String> {
    validate_fill(a);
    let mut out = vec![format!("A {} {}", signed_hex(a.kinds), signed_hex(a.fsw))];
    if a.known_fill {
        out.push("f".to_owned());
        for pc in a.fill_stores.iter().flat_map(|pc| relocated(*pc, copies)) {
            out.push(format!("h {pc:x}"));
        }
    }
    for t in a.st {
        out.push(format!("P {} {:x} {}", signed_hex(t.st), mode(t.mode), signed_hex(t.ulps)));
    }
    for (addr, ulps) in a.mem {
        out.push(format!("Q {} {}", signed_hex(*addr), signed_hex(*ulps)));
    }
    if !a.regs.is_empty() {
        let bits: u32 = a.regs.iter().map(|r| 1 << reg_index(r)).sum();
        out.push(format!("r {bits:x}"));
    }
    for (reg, bits) in a.reg_bits {
        out.push(format!("x {:x} {bits:x}", reg_index(reg)));
    }
    for c in a.initial {
        assert!(!c.data.is_empty(), "an initial-byte condition must match at least one byte");
        let base = match c.base {
            InitialBase::Field(reg, offset) => format!("i{:x}:{:x}", reg_index(reg), offset & M32),
            InitialBase::Reg(reg) => format!("r{:x}", reg_index(reg)),
        };
        let hex: String = c.data.iter().map(|b| format!("{b:02x}")).collect();
        out.push(format!("b {base} {:x} {hex}", c.offset & M32));
    }
    for w in a.within {
        let at = places.get(w.global).unwrap_or_else(|| panic!("a known range of {}, which the test has no place of", w.global));
        out.push(format!("w {:x} {:x} {:x}", at & M32, w.lo & M32, w.hi & M32));
    }
    let line = |base: String, offset: i64, size: i64| format!("m {base} {:x} {}", offset & M32, signed_hex(size));
    for r in a.ranges {
        let base = match r.base {
            Base::Zero => "a".to_owned(),
            Base::Field(reg, offset) => format!("i{:x}:{}", reg_index(reg), signed_hex(offset)),
            Base::At(at) => format!("p{}", signed_hex(at)),
            Base::Vtable(global) => match places.get(global) {
                // A test without the global has no such object.
                None => continue,
                Some(at) => format!("o{}", signed_hex(*at)),
            },
            Base::Items(global, item_base) => match places.get(global) {
                None => continue,
                Some(at) => format!("l{}:{}", signed_hex(*at), signed_hex(item_base)),
            },
            Base::Elements(name, size) => match places.get(name) {
                Some(at) => format!("v{}:{}", signed_hex(*at), signed_hex(size)),
                None if REG_NAMES.contains(&name) => format!("w{:x}:{}", reg_index(name), signed_hex(size)),
                None => continue,
            },
            Base::FieldElements(reg, vector, size) => format!("w{:x}:{}:{}", reg_index(reg), signed_hex(size), signed_hex(vector)),
            Base::Reg(reg) => format!("r{:x}", reg_index(reg)),
        };
        out.push(line(base, r.offset, r.size));
    }
    if a.stub_traces {
        for (pointer, at, offset, size) in stub_trace_ranges() {
            let base = if pointer { format!("p{}", signed_hex(at)) } else { "a".to_owned() };
            out.push(line(base, offset, size));
        }
    }
    for r in a.when {
        for (all, starts, none) in ran_choices(r, copies) {
            let words: Vec<String> = all.iter().map(|x| format!("{x:x}")).chain(starts.iter().map(|x| format!("={x:x}"))).collect();
            let none: Vec<String> = none.iter().map(|x| format!("{x:x}")).collect();
            out.push(format!("c {} / {}", words.join(" "), none.join(" ")));
        }
    }
    for c in a.calls {
        let words: Vec<String> = call_words(c, places).iter().map(|w| format!("{w:x}")).collect();
        out.push(format!("J {} {} {}", signed_hex(LOG_COUNT), signed_hex(LOG_SIZE), words.join(" ")));
    }
    out
}
