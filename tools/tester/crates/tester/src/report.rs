//! The summary and the detailed report, report.txt, and the run's exit status: what
//! each number means is in tools/tester/README.md.

use crate::coverage;
use crate::work::{FillLine, Finding, Line, Results, Skip, TestSlot};
use crate::Args;
use civ3_gen::gen_forms::FormsInfo;
use civ3_gen::harness::{self as h, Snip, Test};
use civ3_gen::known::{self, KNOWN};
use civ3_gen::state::State;
use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::fmt::Write as _;
use std::path::Path;

/// The tester's dwords, which the report names as it does the named globals.
pub const TESTER_SLOTS: &[(i64, &str)] = &[
    (0x20000010, "tester.TLS"),
    (0x20000014, "tester.LAST_ERROR"),
    (0x20000018, "tester.THREAD_ID"),
    (0x2000001c, "tester.HEAP"),
    (0x20000020, "tester.LOG_COUNT (calls logged)"),
    (0x20000024, "tester.LOG_HASH (the calls' hash)"),
    (0x20000028, "tester.LOG_PTR"),
    (0x2000002c, "tester.LOG_END"),
    (0x20000030, "tester.RESULTS (the stubs' next result)"),
    (0x20000034, "tester.RESULTS_START"),
    (0x20000038, "tester.RESULTS_END"),
    (0x2000003c, "tester.HEAP_END"),
    (0x20000040, "tester.ALLOC_LEFT"),
    (0x20000044, "tester.TLS_FAILS"),
    (0x20000058, "tester.FS_PTR"),
    (0x2000005c, "tester.HEAP_START"),
    (0x200000e4, "tester.LAST_BLOCK"),
    (0x20000074, "tester.POINTED_TABLE"),
    (0x20000078, "tester.SPAWNED_UNIT"),
    (0x2000007c, "tester.POPUP_FORM"),
    (0x20000080, "tester.HOF_LEADER"),
    (0x20000084, "tester.HOF_IMAGE"),
    (0x20000088, "tester.DIALOG_ANSWER"),
    (0x20000090, "tester.NEAREST_CITY"),
    (0x20000094, "tester.NO_OCCUPIERS"),
    (0x20000098, "tester.POPUP_ANCHOR"),
    (0x200000a0, "tester.POPUP_CHOICES_LIST"),
    (0x20000140, "tester.TRANSPORT"),
];

/// A float in the shortest digits that read back as it, an exponent from 1e16 up and
/// below 1e-4.
pub fn float_text(v: f64) -> String {
    if v.is_nan() {
        return "nan".to_owned();
    }
    if v.is_infinite() {
        return if v > 0.0 { "inf".to_owned() } else { "-inf".to_owned() };
    }
    let text = format!("{v:e}");
    let (mantissa, exp) = text.split_once('e').unwrap();
    let exp: i32 = exp.parse().unwrap();
    if !(-4..16).contains(&exp) {
        return format!("{mantissa}e{}{:02}", if exp < 0 { '-' } else { '+' }, exp.abs());
    }
    // Fixed notation, with a ".0" if it has no fraction.
    format!("{v:?}")
}

/// `x` as a percentage, right-aligned.
fn pct(x: f64, width: usize, decimals: usize) -> String {
    let s = format!("{:.*}%", decimals, x * 100.0);
    format!("{s:>width$}")
}

pub struct Input<'a> {
    pub tests: &'a [Test],
    pub slots: Vec<TestSlot>,
    pub results: Results,
    pub funcs: &'a [(u32, String)],
    pub forms: Option<&'a FormsInfo>,
    pub untested: &'a [((&'static str, u32), String)],
    /// The hand-written functions the overrides suite has no world of yet, with why.
    pub untested_overrides: &'a [(String, String)],
    /// (start, size, name), sorted.
    pub places: &'a [(i64, i64, String)],
    pub prog: &'a civ3_recomp::cfg::Program,
    pub hand_written: &'a [(u32, String)],
    pub warnings: &'a Warnings<'a>,
    /// The hand-written functions the tables stub, with their reasons.
    pub stubs: &'a crate::stubs::Account,
}

// The lifter's warnings.

pub struct Warnings<'a> {
    pub expected: BTreeMap<&'static str, usize>,
    pub unexpected: Vec<(String, Vec<&'a Test>)>,
}

fn hex8(s: &str) -> Option<u32> {
    if s.len() >= 8 && s.is_char_boundary(8) && s.as_bytes()[..8].iter().all(|c| c.is_ascii_digit() || (b'a'..=b'f').contains(c)) {
        u32::from_str_radix(&s[..8], 16).ok()
    } else {
        None
    }
}

/// `_LIFT_ERROR`, on the warning's address and what follows it.
fn is_lift_error(w: &str) -> bool {
    let Some(rest) = w.get(8..).and_then(|r| r.strip_prefix(": lift error at ")) else { return false };
    hex8(w).is_some() && hex8(rest).is_some() && rest[8..].starts_with(": ")
}

/// Splits the lifter's warnings into expected ones, counted by kind, and the others,
/// each with the tests whose code it is in. Expected are flags read after a `div`,
/// which leaves them undefined (the tests mask them, and the lifter's choice is free),
/// lift errors in tests whose known difference allows the trap they cause, and the
/// traps of the guests' checks of their answers. Anything else means the lifted code
/// is not what the test meant to check.
pub fn check_warnings<'a>(warnings: &[(String, String)], tests: &'a [Test]) -> Warnings<'a> {
    let mut by_entry: HashMap<u32, Vec<&Test>> = HashMap::new();
    let mut checking: BTreeSet<u32> = BTreeSet::new();
    for t in tests {
        let mut seen = BTreeSet::new();
        for s in std::iter::once(&t.snip).chain(t.snip.deps.iter()) {
            if seen.insert(std::sync::Arc::as_ptr(s)) {
                by_entry.entry(s.entry() as u32).or_default().push(t);
                if s.answers {
                    checking.insert(s.entry() as u32);
                }
            }
        }
    }
    let mut out = Warnings { expected: BTreeMap::new(), unexpected: Vec::new() };
    for (w, provider) in warnings {
        // The recompiler gives what last set the flag of a flag warning.
        if matches!(provider.as_str(), "div" | "idiv") {
            *out.expected.entry("flag read after div (undefined)").or_default() += 1;
            continue;
        }
        let entry = hex8(w).filter(|_| w[8..].starts_with(':'));
        let users = entry.and_then(|e| by_entry.get(&e)).cloned().unwrap_or_default();
        if !users.is_empty() && entry.is_some_and(|e| checking.contains(&e)) && w[8..].starts_with(": ud2 at ") {
            *out.expected.entry("a stub's check of its answer (ud2)").or_default() += 1;
            continue;
        }
        if is_lift_error(w) && !users.is_empty() && users.iter().all(|t| t.known.is_some_and(|k| k.allow.kinds & known::STATUS != 0)) {
            *out.expected.entry("lift error, allowed as a known difference").or_default() += 1;
            continue;
        }
        out.unexpected.push((w.clone(), users));
    }
    out
}

// Naming addresses.

struct Namer<'a> {
    places: &'a [(i64, i64, String)],
    pattern: regex::Regex,
}

impl<'a> Namer<'a> {
    fn new(places: &'a [(i64, i64, String)]) -> Self {
        Namer { places, pattern: regex::Regex::new(r"\[([0-9a-f]{8})\]").unwrap() }
    }

    /// A failing state's line with each address in brackets followed by the named
    /// global or tester's dword it is in, and its offset there.
    fn name(&self, line: &str) -> String {
        self.pattern
            .replace_all(line, |m: &regex::Captures| {
                let a = i64::from_str_radix(&m[1], 16).unwrap();
                let mut k = self.places.partition_point(|p| p.0 <= a) as i64 - 1;
                // The nearest start below may be a dword inside a larger table.
                while k >= 0 && {
                    let p = &self.places[k as usize];
                    p.0 + p.1 <= a && a - p.0 < 0x10000
                } {
                    k -= 1;
                }
                if k < 0 || a >= self.places[k as usize].0 + self.places[k as usize].1 {
                    return m[0].to_owned();
                }
                let p = &self.places[k as usize];
                let off = a - p.0;
                let plus = if off != 0 { format!("+{off:#x}") } else { String::new() };
                format!("[{} {}{plus}]", &m[1], p.2)
            })
            .into_owned()
    }
}

fn state_str(st: &State) -> String {
    let mut s = String::new();
    for (k, n) in h::REG_NAMES.iter().enumerate() {
        let _ = write!(s, "{n}={:08x} ", st.regs[k]);
    }
    let _ = write!(s, "eflags={:08x}", st.eflags);
    if let Some(x) = &st.x87 {
        let vals: Vec<f64> = x.regs.iter().map(|r| f64::from_bits(*r)).collect();
        let top = (x.sw >> 11) & 7;
        let _ = write!(s, "\n      x87 cw={:04x} sw={:04x} tag={:04x} ", x.cw, x.sw, x.tag);
        let shown: Vec<String> = (0..8)
            .filter(|k| (x.tag >> (2 * ((top + k) & 7))) & 3 != 3)
            .map(|k| format!("st{k}={}", float_text(vals[((top + k) & 7) as usize])))
            .collect();
        s.push_str(&shown.join(" "));
    }
    if st.write_count() != 0 {
        s.push_str("\n      mem ");
        let shown: Vec<String> = st
            .writes()
            .map(|(a, d)| {
                let mut one = format!("[{a:08x}]=");
                for b in d {
                    let _ = write!(one, "{b:02x}");
                }
                one
            })
            .collect();
        s.push_str(&shown.join(" "));
    }
    s
}

fn regenerate_state(t: &Test, index: usize, seed: i64) -> State {
    let mut rng = t.state_rng(seed);
    let mut st = State::default();
    for k in 0..=index {
        if let Err(e) = t.gen_.make(&mut rng, k, &mut st) {
            panic!("{} | {}, state {k}: {e:?}", t.group, t.desc);
        }
    }
    st
}

/// The copies of game functions in the tests' code: (start, end, the game address of
/// the start, label), by start.
fn copy_spans(tests: &[Test]) -> Vec<(i64, i64, i64, String)> {
    let mut seen = BTreeSet::new();
    let mut out = Vec::new();
    for t in tests {
        for s in std::iter::once(&t.snip).chain(t.snip.deps.iter()) {
            if let Some((lo, _, _)) = s.copy_of
                && seen.insert(std::sync::Arc::as_ptr(s))
            {
                let (a, b) = s.span();
                out.push((a, b, lo, s.name.clone()));
            }
        }
    }
    out.sort();
    out
}

/// The game address of an address in the tests' code, from the copies' places, or
/// the check of a guest's answer, or the tester's.
struct GameAddress {
    spans: Vec<(i64, i64, i64, String)>,
    checks: Vec<(i64, i64, String)>,
}

impl GameAddress {
    fn new(tests: &[Test]) -> Self {
        let mut checks: BTreeSet<(i64, i64, String)> = BTreeSet::new();
        for t in tests {
            for s in &t.snip.deps {
                if s.answers {
                    let (a, b) = s.span();
                    checks.insert((a, b, s.name.clone()));
                }
            }
        }
        GameAddress { spans: copy_spans(tests), checks: checks.into_iter().collect() }
    }

    fn at(&self, eip: i64) -> String {
        let k = self.spans.partition_point(|s| s.0 <= eip);
        if k > 0 && eip < self.spans[k - 1].1 {
            let s = &self.spans[k - 1];
            return format!("{:08x}", s.2 + eip - s.0);
        }
        let k = self.checks.partition_point(|c| c.0 <= eip);
        if k > 0 && eip < self.checks[k - 1].1 {
            return format!("the check of {}'s answer (answers.rs)", self.checks[k - 1].2);
        }
        format!("tester {eip:08x}")
    }
}

/// `f"{g} ({c})"` of a group's states, the most first and ties as they came, at most
/// four, and how many more.
fn group_list(groups: &[(String, usize)]) -> String {
    let mut sorted: Vec<&(String, usize)> = groups.iter().collect();
    sorted.sort_by_key(|g| std::cmp::Reverse(g.1));
    let names: Vec<String> = sorted.iter().take(4).map(|(g, c)| format!("{} ({c})", g.strip_prefix("override ").unwrap_or(g))).collect();
    let more = if groups.len() > 4 { format!(" and {} more", groups.len() - 4) } else { String::new() };
    format!("{}{more}", names.join(", "))
}

fn add_group(groups: &mut Vec<(String, usize)>, g: &str) {
    match groups.iter_mut().find(|e| e.0 == g) {
        Some(e) => e.1 += 1,
        None => groups.push((g.to_owned(), 1)),
    }
}

fn fill_line_text(id: usize, g: &FillLine) -> String {
    format!("G {id:x} {:x} {}{}{}", g.state, g.cause, g.fields, g.apart)
}

/// The overrides states whose outcome depends on the bytes they do not write, summed
/// by what differs and where the original's runs on the two fills went apart, with
/// the groups they are in. States the trace did not run for count under "untraced".
fn fill_sums(tests: &[Test], lines: &BTreeMap<usize, &Vec<FillLine>>, namer: &Namer) -> Vec<String> {
    let at = GameAddress::new(tests);
    let place = |a: u32| -> String {
        let text = namer.name(&format!(" [{a:08x}]"));
        if text != format!(" [{a:08x}]") {
            return text;
        }
        let a = a as i64;
        for (lo, hi, what) in [
            (h::DEEP_STACK, h::ESP0, "stack below the entry"),
            (h::ESP0, h::ESP0 + 0x1000, "stack above the entry"),
            (h::DATA, h::DATA + h::DATA_SIZE, "data"),
            (h::BIG, h::BIG + h::BIG_SIZE, "BIG"),
            (h::OUT, h::OUT + h::OUT_SIZE, "tester's slots"),
        ] {
            if lo <= a && a < hi {
                return format!(" [{a:08x} {what}]");
            }
        }
        text
    };
    let mut sums: BTreeMap<(String, String), (usize, Vec<(String, usize)>)> = BTreeMap::new();
    for (tid, gs) in lines {
        let t = &tests[*tid];
        for g in gs.iter() {
            if g.cause == "copy" || g.cause == "masked" {
                continue;
            }
            let mut parts = Vec::new();
            if let Some(b) = g.apart.branch {
                parts.push(format!("branch at {}", at.at(b as i64)));
            }
            if let Some((eip, addr)) = g.apart.write {
                parts.push(format!("written at {}{}", at.at(eip as i64), place(addr)));
            }
            if let Some((eip, addr)) = g.apart.read {
                parts.push(format!("read at {}{}", at.at(eip as i64), place(addr)));
            }
            if let Some((a, b)) = &g.apart.reference {
                parts.push(format!("the reference {a}/{b}"));
            }
            let where_ = if parts.is_empty() { "untraced".to_owned() } else { parts.join(", ") };
            let e = sums.entry((g.cause.clone(), where_)).or_default();
            e.0 += 1;
            add_group(&mut e.1, &t.group);
        }
    }
    let mut sorted: Vec<_> = sums.into_iter().collect();
    sorted.sort_by_key(|s| std::cmp::Reverse(s.1.0));
    sorted.iter().map(|((cause, at), (n, groups))| format!("  {n:6}  {cause:10} {at}  in {}", group_list(groups))).collect()
}

/// The overrides tests' states not compared, summed by how the original ended and
/// the game address where it stopped, with the tests they are in.
fn uncompared(tests: &[Test], skipped: &BTreeMap<usize, &Vec<Skip>>) -> Vec<String> {
    let at = GameAddress::new(tests);
    let mut order: Vec<(String, String)> = Vec::new();
    let mut sums: HashMap<(String, String), (usize, Vec<(String, usize)>)> = HashMap::new();
    for (tid, zs) in skipped {
        let t = &tests[*tid];
        if t.suite != "overrides" || t.variant_of.is_some() {
            continue;
        }
        for z in zs.iter() {
            // What follows the last slash of "<lifted>/<reference>".
            let mut how = z.reference.rsplit('/').next().unwrap().to_owned();
            if how == "fault" && h::DEEP_STACK - 0x10000 <= z.reference_fault as i64 && (z.reference_fault as i64) < h::STACK + 0x1000 {
                how = "fault below the stack".to_owned();
            }
            let key = (format!("{}: {how}", if z.trapped { "trapped" } else { "inconclusive" }), at.at(z.eip as i64));
            let e = sums.entry(key.clone()).or_insert_with(|| {
                order.push(key);
                Default::default()
            });
            e.0 += 1;
            add_group(&mut e.1, &t.group);
        }
    }
    let mut sorted: Vec<&(String, String)> = order.iter().collect();
    sorted.sort_by_key(|k| std::cmp::Reverse(sums[*k].0));
    sorted
        .iter()
        .map(|k| {
            let (n, groups) = &sums[*k];
            format!("  {n:6}  {:40} at {}  in {}", k.0, k.1, group_list(groups))
        })
        .collect()
}

/// The overrides tests' calls of a generic callback from an indirect call whose
/// caller reads its result, which fault at ANSWER_FAULT plus the offset of the call's
/// return address: by the call's game address, with the groups they are in.
fn answer_sites(tests: &[Test], fails: &BTreeMap<usize, Vec<&Line>>, skipped: &BTreeMap<usize, &Vec<Skip>>) -> Vec<String> {
    const FAULT: i64 = civ3_gen_stubs::consts::ANSWER_FAULT;
    let spans = copy_spans(tests);
    let mut order: Vec<String> = Vec::new();
    let mut sums: HashMap<String, (usize, Vec<(String, usize)>)> = HashMap::new();
    let mut add = |tid: usize, pair: (u64, u64)| {
        let t = &tests[tid];
        if t.suite != "overrides" || t.variant_of.is_some() {
            return;
        }
        for v in [pair.0 as i64, pair.1 as i64] {
            if !(FAULT <= v && v < FAULT + 0x1000000) {
                continue;
            }
            let ret = h::CODE_BASE + v - FAULT;
            let k = spans.partition_point(|s| s.0 <= ret);
            let at = if k > 0 && ret < spans[k - 1].1 {
                format!("{:08x} in {}", spans[k - 1].2 + ret - spans[k - 1].0, spans[k - 1].3)
            } else {
                format!("tester {ret:08x}")
            };
            let e = sums.entry(at.clone()).or_insert_with(|| {
                order.push(at);
                Default::default()
            });
            e.0 += 1;
            add_group(&mut e.1, &t.group);
            break;
        }
    };
    for (tid, ls) in fails {
        for l in ls {
            if let Some(pair) = l.faults {
                add(*tid, pair);
            }
        }
    }
    for (tid, zs) in skipped {
        for z in zs.iter() {
            add(*tid, (z.lifted_fault, z.reference_fault));
        }
    }
    let mut sorted: Vec<&String> = order.iter().collect();
    sorted.sort_by_key(|k| std::cmp::Reverse(sums[*k].0));
    sorted
        .iter()
        .map(|k| {
            let (n, groups) = &sums[*k];
            format!("  {n:6}  return address {k}  in {}", group_list(groups))
        })
        .collect()
}

/// What the overrides tests' states reach of a hand-written function's original.
struct CoverageRow {
    share: f64,
    name: String,
    va: i64,
    reached: usize,
    total: usize,
    both: usize,
    one: usize,
    branches: usize,
    missed: BTreeSet<u32>,
    /// Each block never reached that a reached block leads to, with that block.
    frontier: Vec<(u32, u32)>,
    blocks: BTreeSet<u32>,
}

/// What the overrides tests' states reach of each hand-written function's original
/// under the reference: of its blocks (the recompiler's, of a copy), those a block the
/// reference ran covers the start of; of its conditional branches, those taken both
/// ways and those taken one way. A group's tests are of the functions whose copies its
/// tests have hand-written, and reach them in any copy of their originals. The least
/// reached first.
fn function_coverage(input: &Input) -> Vec<CoverageRow> {
    use civ3_recomp::cfg::Kind;
    let hand: HashMap<u32, &String> = input.hand_written.iter().map(|(e, n)| (*e, n)).collect();
    let mut by_group: BTreeMap<&str, Vec<&Test>> = BTreeMap::new();
    for t in input.tests {
        if t.suite == "overrides" && t.variant_of.is_none() {
            by_group.entry(&t.group).or_default().push(t);
        }
    }
    let va_of = |s: &Snip| {
        let c = s.copy_of.unwrap();
        c.0 + c.1
    };
    let strip = |cxx: &str| -> String {
        let s = cxx.strip_prefix("civ3::").unwrap_or(cxx);
        let Some(s) = s.strip_prefix("civ3_").or_else(|| s.strip_prefix("jgl_")) else { return cxx.to_owned() };
        s.strip_prefix("tested_").unwrap_or(s).to_owned()
    };
    let mut names: HashMap<i64, String> = HashMap::new();
    let mut reached: HashMap<i64, BTreeSet<u32>> = HashMap::new();
    let mut shapes: HashMap<i64, Snip> = HashMap::new();
    for ts in by_group.values() {
        let mut copies: Vec<&Snip> = Vec::new();
        let mut seen = BTreeSet::new();
        for t in ts {
            for s in std::iter::once(&t.snip).chain(t.snip.deps.iter()) {
                if s.copy_of.is_some() && seen.insert(std::sync::Arc::as_ptr(s)) {
                    copies.push(s);
                }
            }
        }
        let own: HashMap<i64, &String> = copies.iter().filter_map(|s| hand.get(&(s.entry() as u32)).map(|n| (va_of(s), *n))).collect();
        for (va, cxx) in &own {
            names.entry(*va).or_insert_with(|| strip(cxx));
        }
        let mut spans: Vec<(u32, u32)> = ts.iter().flat_map(|t| input.results.covered.get(&(t.tid as u32)).into_iter().flatten().copied()).collect();
        spans.sort_unstable();
        let hit = |a: u32| -> bool {
            let mut k = spans.partition_point(|s| s.0 <= a) as i64 - 1;
            while k >= 0 && spans[k as usize].0 as u64 + 0x1000 > a as u64 {
                let s = spans[k as usize];
                if s.0 <= a && (a as u64) < s.0 as u64 + s.1 as u64 {
                    return true;
                }
                k -= 1;
            }
            false
        };
        for s in copies {
            let va = va_of(s);
            let Some(f) = input.prog.functions.get(&(s.entry() as u32)) else { continue };
            if !own.contains_key(&va) {
                continue;
            }
            shapes.entry(va).or_insert_with(|| s.clone());
            let (lo, _, _) = s.copy_of.unwrap();
            let start = s.span().0;
            let got = reached.entry(va).or_default();
            for b in &f.blocks {
                if hit(b.start) {
                    got.insert((lo + b.start as i64 - start) as u32);
                }
            }
        }
    }
    let mut rows = Vec::new();
    for (va, s) in &shapes {
        let f = &input.prog.functions[&(s.entry() as u32)];
        let (lo, _, _) = s.copy_of.unwrap();
        let start = s.span().0;
        let game = |a: u32| (lo + a as i64 - start) as u32;
        let got = reached.get(va).cloned().unwrap_or_default();
        let (mut both, mut one, mut branches) = (0, 0, 0);
        let block_starts: BTreeSet<u32> = f.blocks.iter().map(|b| b.start).collect();
        let mut frontier: BTreeSet<(u32, u32)> = BTreeSet::new();
        for b in &f.blocks {
            let succs: BTreeSet<u32> = b.succs.iter().copied().collect();
            if !got.contains(&game(b.start)) {
                continue;
            }
            if b.kind == Kind::Jcc && succs.len() == 2 {
                branches += 1;
                let taken = succs.iter().filter(|x| got.contains(&game(**x))).count();
                both += (taken == 2) as usize;
                one += (taken == 1) as usize;
            }
            for x in &succs {
                if block_starts.contains(x) && !got.contains(&game(*x)) {
                    frontier.insert((game(*x), game(b.start)));
                }
            }
        }
        let blocks: BTreeSet<u32> = block_starts.iter().map(|b| game(*b)).collect();
        let missed: BTreeSet<u32> = blocks.difference(&got).copied().collect();
        let (n, m) = (blocks.len(), blocks.intersection(&got).count());
        rows.push(CoverageRow {
            share: if n != 0 { m as f64 / n as f64 } else { 1.0 },
            name: names[va].clone(),
            va: *va,
            reached: m,
            total: n,
            both,
            one,
            branches,
            missed,
            frontier: frontier.into_iter().collect(),
            blocks,
        });
    }
    rows.sort_by(|a, b| a.share.partial_cmp(&b.share).unwrap().then_with(|| a.name.cmp(&b.name)));
    rows
}

fn coverage_lines(rows: &[CoverageRow], listed: &HashMap<&str, &coverage::Unreachable>) -> (Vec<String>, Vec<String>) {
    let sum = |f: fn(&CoverageRow) -> usize| rows.iter().map(f).sum::<usize>();
    let under: Vec<&CoverageRow> = rows.iter().filter(|r| r.share < coverage::FLOOR).collect();
    let mut hist = [0usize; 10];
    for r in rows {
        hist[((r.share * 10.0) as usize).min(9)] += 1;
    }
    let shares: Vec<String> = (0..10).filter(|k| hist[*k] != 0).map(|k| format!("{}-{}%: {}", 10 * k, 10 * k + 10, hist[k])).collect();
    let summary = vec![
        format!(
            "overrides coverage of the originals under the reference: {} of {} blocks reached; of the {} conditional branches reached, {} taken both ways and {} one way; {} of {} functions reached whole",
            sum(|r| r.reached),
            sum(|r| r.total),
            sum(|r| r.branches),
            sum(|r| r.both),
            sum(|r| r.one),
            rows.iter().filter(|r| r.reached == r.total).count(),
            rows.len()
        ),
        format!("  functions by share of blocks reached: {}", shares.join(", ")),
        format!(
            "  under the floor of {}: {} functions, {} of them listed (coverage::EXCEPTIONS)",
            pct(coverage::FLOOR, 0, 0),
            under.len(),
            under.iter().filter(|r| listed.contains_key(r.name.as_str())).count()
        ),
    ];
    let lines = rows
        .iter()
        .map(|r| {
            let mut s = format!(
                "  {} {:4}/{:<4} blocks, branches both ways {:3}, one way {:3} of {:3}  {} ({:08x})",
                pct(r.share, 6, 1),
                r.reached,
                r.total,
                r.both,
                r.one,
                r.branches,
                r.name,
                r.va
            );
            if listed.contains_key(r.name.as_str()) {
                s.push_str(" [listed]");
            }
            if !r.missed.is_empty() {
                let shown: Vec<String> = r.frontier.iter().take(12).map(|(a, b)| format!("{a:08x}<-{b:08x}")).collect();
                let _ = write!(s, "  never reached {}, entered at: {}", r.missed.len(), shown.join(" "));
                if r.frontier.len() > 12 {
                    s.push_str(" ...");
                }
                // DIFFTEST_MISSED lists every block never reached, for a coverage exception's list.
                if std::env::var_os("DIFFTEST_MISSED").is_some() {
                    let all: Vec<String> = r.missed.iter().map(|a| format!("{a:08x}")).collect();
                    let _ = write!(s, "; never reached: {}", all.join(" "));
                }
            }
            s
        })
        .collect();
    (summary, lines)
}

/// What ranges.check found of the states: the states by group, and by group and input
/// the random and edge states and the first why.
struct RangeFindings {
    states: BTreeMap<String, u32>,
    inputs: BTreeMap<(String, String), (u32, u32, String)>,
}

fn range_findings(input: &Input) -> RangeFindings {
    let mut out = RangeFindings { states: BTreeMap::new(), inputs: BTreeMap::new() };
    // Each test's in the order of the files its findings were in: a first why comes
    // from the first of them.
    let mut ids: Vec<(String, u32)> = input.results.findings.keys().map(|id| (format!("{id:x}.0.tsv"), *id)).collect();
    ids.sort();
    for (_, id) in ids {
        let (states, list): &(u32, Vec<Finding>) = &input.results.findings[&id];
        let group = &input.tests[id as usize].group;
        *out.states.entry(group.clone()).or_default() += states;
        for f in list {
            let e = out.inputs.entry((group.clone(), f.input.clone())).or_insert((0, 0, String::new()));
            e.0 += f.random;
            e.1 += f.edge;
            if e.2.is_empty() {
                e.2 = f.why.clone();
            }
        }
    }
    out
}

/// The verdict on the functions under test that the record has no values of
/// (civ3_recomp::stamp::judge), with today's sessions; none without a record.
fn unrecorded(input: &Input) -> Option<(civ3_recomp::stamp::Unrecorded, usize)> {
    let rec = civ3_gen_checks::ranges::record()?;
    let fail = |e: civ3_recomp::util::RecompileError| -> ! { panic!("the record's stamp: {}", e.0) };
    let data = std::fs::read(civ3_gen_checks::ranges::data_path()).unwrap_or_else(|e| panic!("ranges.bin: {e}"));
    let stamp = civ3_recomp::ranges::stamp_of(&data).unwrap_or_else(|e| fail(e));
    let list = civ3_recomp::stamp::session_list(&civ3_recomp::util::repo_root()).unwrap_or_else(|e| fail(e));
    let table = civ3_recomp::evidence::unrecorded_names().unwrap_or_else(|e| fail(e));
    let keys = civ3_gen_checks::ranges::keys();
    let names: BTreeSet<&str> = input.tests.iter().filter(|t| t.suite == "overrides").filter_map(|t| t.group.strip_prefix("override ")).collect();
    // Not the tester's own examples (tools/tester/overrides), which are no functions
    // of the game: no session could call them.
    let functions: Vec<(&str, civ3_recomp::stamp::Function)> = names.into_iter().filter_map(|n| Some((n, keys.function(n)?))).collect();
    let recorded = |f: civ3_recomp::stamp::Function| rec.raw.function(&keys.function_text(f.0, f.1)).is_some();
    Some((civ3_recomp::stamp::judge(&functions, recorded, &stamp, &list, &table), list.len()))
}

/// The summary's and the report's lines of the record's findings, and how many
/// functions under test it fails on.
fn ranges_report(input: &Input, f: &RangeFindings) -> (Vec<String>, Vec<String>, usize) {
    let verdict = unrecorded(input);
    let total: u32 = f.states.values().sum();
    let mut summary = vec![format!(
        "overrides states with values outside the real games' (ranges.rs): {total} in {} groups; {}",
        f.states.len(),
        match &verdict {
            None => "functions the record has no values of: not judged (no record)".to_owned(),
            Some((u, _)) => format!(
                "functions the record has no values of: {} it is stale for, {} that no session calls without an entry in unrecorded.toml, {} explained there",
                u.stale.len(),
                u.unexplained.len(),
                u.explained.len()
            ),
        }
    )];
    let mut failing = 0;
    if let Some((u, sessions)) = &verdict {
        failing = u.stale.len() + u.unexplained.len();
        let mut fails: Vec<String> = u
            .stale
            .iter()
            .map(|(name, lacking)| {
                let which = if lacking.len() == *sessions { format!("none of the {sessions} sessions' stamps has it") } else { format!("the stamps of {} sessions lack it: {}", lacking.len(), lacking.join(" ")) };
                format!("the record is stale for {name}: run tools/tests/ranges.sh ({which})")
            })
            .collect();
        fails.extend(u.unexplained.iter().map(|name| {
            format!("[overrides] {name}: no session calls it, and tools/tester/data/unrecorded.toml has no entry of it: add one, whose why says what state of the game its callers need that the sessions do not play, with every call site, taker and slot of it as evidence")
        }));
        for line in fails.iter().take(40) {
            summary.push(line.clone());
        }
        if fails.len() > 40 {
            summary.push(format!("  ... {} more", fails.len() - 40));
        }
    }
    let mut lines = vec!["## overrides states with values outside the real games' (ranges.rs): by group and input, the random and edge states with a value outside, and the first one's reason".to_owned()];
    let mut groups: Vec<(&String, &u32)> = f.states.iter().collect();
    groups.sort_by_key(|(g, n)| (std::cmp::Reverse(**n), (*g).clone()));
    for (g, n) in groups {
        lines.push(format!("  {n:6} states  {g}"));
        let mut inputs: Vec<(&String, &(u32, u32, String))> = f.inputs.iter().filter(|((group, _), _)| group == g).map(|((_, i), e)| (i, e)).collect();
        inputs.sort_by_key(|(i, e)| (std::cmp::Reverse(e.0 + e.1), (*i).clone()));
        for (i, (random, edges, why)) in inputs {
            lines.push(format!("      {random:6} random {edges:6} edge  {i}: {why}"));
        }
    }
    if let Some((u, _)) = &verdict
        && !u.explained.is_empty()
    {
        lines.push(String::new());
        lines.push("## overrides functions that no session calls, as tools/tester/data/unrecorded.toml explains (not checked against real games' values)".to_owned());
        lines.extend(u.explained.iter().map(|g| format!("  {g}")));
    }
    (summary, lines, failing)
}

/// The stubs of hand-written functions (#394): the summary's line, and the body's
/// section, which lists them all once by reason, then by group those that the tested
/// function calls itself and those that only its copies reach.
fn stubs_report(input: &Input) -> (String, Vec<String>) {
    let account = input.stubs;
    let tag = |e: &u32| {
        let (name, why) = &account.stubbed[e];
        format!("{name} ({})", why.label())
    };
    let mut groups: BTreeMap<&str, (BTreeSet<u32>, BTreeSet<u32>)> = BTreeMap::new();
    for t in input.tests.iter().filter(|t| t.suite == "overrides") {
        for (e, called) in t.stubbed.iter().filter(|(e, _)| account.stubbed.contains_key(e)) {
            let g = groups.entry(t.group.as_str()).or_default();
            if *called { g.0.insert(*e) } else { g.1.insert(*e) };
        }
    }
    for (called, reached) in groups.values_mut() {
        reached.retain(|e| !called.contains(e));
    }
    let reached: BTreeSet<u32> = groups.values().flat_map(|(c, r)| c.iter().chain(r)).copied().collect();
    let pairs: usize = groups.values().map(|(c, _)| c.len()).sum();
    let by_reason: Vec<(civ3_gen_stubs::why::Why, usize)> = account.by_reason().into_iter().filter(|(_, n)| *n != 0).collect();
    let summary = format!(
        "overrides stubs of hand-written functions (why.rs), each stubbed in every test but its own: {} ({}); the tests of {} groups reach {} of them, {} called by the tested function itself",
        account.stubbed.len(),
        by_reason.iter().map(|(w, n)| format!("{} {n}", w.label())).collect::<Vec<_>>().join(", "),
        groups.len(),
        reached.len(),
        pairs
    );
    let mut lines = vec!["## overrides: the stubs of hand-written functions by reason (why.rs), then by group those the tested function calls and those only its copies reach".to_owned()];
    for (why, n) in &by_reason {
        let mut names: Vec<&str> = account.stubbed.values().filter(|(_, w)| w == why).map(|(name, _)| name.as_str()).collect();
        names.sort_unstable();
        lines.push(format!("  {} ({n}): {}", why.label(), names.join(" ")));
    }
    let sorted = |set: &BTreeSet<u32>| {
        let mut out: Vec<String> = set.iter().map(tag).collect();
        out.sort_unstable();
        out.join(", ")
    };
    for (group, (called, reached)) in &groups {
        let mut parts = Vec::new();
        if !called.is_empty() {
            parts.push(format!("calls {}", sorted(called)));
        }
        if !reached.is_empty() {
            parts.push(format!("reaches {}", sorted(reached)));
        }
        lines.push(format!("  {group}: {}", parts.join("; ")));
    }
    (summary, lines)
}

/// A crash test's states (overrides.toml's crash_args) that the original ran to its end: each is to crash, as the
/// original does on it, so one that does not is not the crash, and fails its test.
fn crash_ran(t: &Test, c: &civ3_engine::results::Counts) -> u32 {
    if t.traps && t.suite == "overrides" { c.pass + c.fail + c.known } else { 0 }
}

fn uncompared_count(t: &Test, c: &civ3_engine::results::Counts) -> u32 {
    c.inconclusive + if t.traps { 0 } else { c.trapped }
}

/// Writes the report; the exit status.
pub fn write(input: &Input, args: &Args, path: &Path) -> i32 {
    let tests = input.tests;
    let namer = Namer::new(input.places);
    let has = |t: &Test| input.slots[t.tid].has_counts != 0;
    let counts = |t: &Test| input.slots[t.tid].counts;
    let lines_of = |t: &Test| input.results.lines.get(&(t.tid as u32)).map_or(&[][..], |l| &l[..]);
    let warnings = input.warnings;
    let missing = tests.iter().filter(|t| !has(t)).count();

    // Tests, failing tests, tests that compared nothing, compared states, failing
    // states, known differences, trapped, inconclusive.
    let mut suites: BTreeMap<&str, [u64; 8]> = BTreeMap::new();
    type Key<'a> = (&'a str, &'a str);
    let mut groups_fail: BTreeMap<Key, Vec<&Test>> = BTreeMap::new();
    let mut groups_none: BTreeMap<Key, Vec<&Test>> = BTreeMap::new();
    let mut groups_known: BTreeMap<Key, Vec<&Test>> = BTreeMap::new();
    let mut groups_all: HashMap<Key, usize> = HashMap::new();
    let mut known_states: HashMap<&str, u64> = HashMap::new();
    for t in tests {
        let c = counts(t);
        let s = suites.entry(t.suite).or_default();
        s[0] += 1;
        s[3] += (c.pass + c.fail + c.known) as u64;
        s[4] += c.fail as u64;
        s[5] += c.known as u64;
        s[6] += c.trapped as u64;
        s[7] += c.inconclusive as u64;
        let key = (t.suite, t.group.as_str());
        *groups_all.entry(key).or_default() += 1;
        if c.known != 0 {
            // A test without an entry of its own knows its states through an ALSO entry's.
            let entry = t.known.or_else(|| t.also.first().copied()).expect("a known difference's test");
            *known_states.entry(entry.pattern).or_default() += c.known as u64;
        }
        // Each test on its own: a state that differs beyond its known difference
        // fails it, whatever its group shows otherwise.
        if c.fail != 0 || !has(t) || crash_ran(t, &c) != 0 {
            s[1] += 1;
            groups_fail.entry(key).or_default().push(t);
        } else if c.pass + c.fail + c.known + if t.traps { c.trapped } else { 0 } == 0 {
            s[1] += 1;
            s[2] += 1;
            groups_none.entry(key).or_default().push(t);
        } else if c.known != 0 {
            groups_known.entry(key).or_default().push(t);
        }
    }
    let on_overrides = tests.iter().any(|t| t.suite == "overrides");

    // The overrides tests' states that the original does not run to its end, by
    // group: each is one that no game makes, and fails its group.
    let mut counts_of: Vec<(u32, &Test)> = tests.iter().filter(|t| has(t) && t.suite == "overrides").map(|t| (uncompared_count(t, &counts(t)), t)).collect();
    counts_of.sort_by(|a, b| b.0.cmp(&a.0).then_with(|| a.1.group.cmp(&b.1.group)).then_with(|| a.1.desc.cmp(&b.1.desc)));
    let mut by_group: BTreeMap<&str, u64> = BTreeMap::new();
    for (n, t) in &counts_of {
        *by_group.entry(&t.group).or_default() += *n as u64;
    }
    let uncompared_groups: Vec<(&str, u64)> = by_group.iter().filter(|(_, n)| **n != 0).map(|(g, n)| (*g, *n)).collect();

    // The overrides tests' states whose outcome depends on the bytes they do not
    // write, by group: each reads garbage, which no game gives the code, and fails
    // its group. There are no exceptions.
    let mut by_fill_group: BTreeMap<&str, [u64; 5]> = BTreeMap::new();
    let mut fill_causes: HashMap<&str, BTreeMap<&str, u64>> = HashMap::new();
    let mut fill_lines: BTreeMap<usize, &Vec<FillLine>> = BTreeMap::new();
    for t in tests {
        let slot = &input.slots[t.tid];
        if slot.has_fills != 0 {
            let e = by_fill_group.entry(&t.group).or_default();
            for k in 0..5 {
                e[k] += slot.fills[k] as u64;
            }
        }
        if let Some(gs) = input.results.fills.get(&(t.tid as u32)) {
            fill_lines.insert(t.tid, gs);
            for g in gs {
                *fill_causes.entry(&t.group).or_default().entry(&g.cause).or_default() += 1;
            }
        }
    }
    let any_fills = input.slots.iter().any(|s| s.has_fills != 0);
    let fill_groups: Vec<(&str, [u64; 5])> = by_fill_group.iter().filter(|(_, c)| c[1] != 0).map(|(g, c)| (*g, *c)).collect();

    // Counts independent of unset values are a regression signal in the default
    // run. Count::Unset keeps the precise per-state allowance, with evidence why
    // its sample count cannot bound another code/stack layout.
    let mut miscounted = Vec::new();
    if args.default_run {
        for kn in KNOWN {
            let n = known_states.get(kn.pattern).copied().unwrap_or(0) as i64;
            if kn.states.mismatch(n, args.filter.is_some()) {
                miscounted.push((kn, n));
            }
        }
    }

    let mut summary = vec![
        format!("seed {}, {} random initial states per test (24 or 32 for some variants; functions: 24, and up to 72 more until one is compared)", args.seed, args.states),
        String::new(),
        format!("{:8} {:>26}   {:>53}", "", "tests", "states"),
        format!("{:8} {:>8} {:>8} {:>8}   {:>10} {:>9} {:>9} {:>9} {:>12}", "suite", "all", "failing", "no state", "compared", "failing", "known", "trapped", "inconcl."),
    ];
    let row = |name: &str, s: &[u64; 8]| format!("{name:8} {:8} {:8} {:8}   {:10} {:9} {:9} {:9} {:12}", s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7]);
    let mut total = [0u64; 8];
    for (name, s) in &suites {
        summary.push(row(name, s));
        for k in 0..8 {
            total[k] += s[k];
        }
    }
    summary.push(row("total", &total));
    summary.extend(
        [
            "",
            "no state: tests that compared no state (they fail); known: compared states that differ only as a known",
            "difference allows; trapped: states that trapped the same way on both sides, so only the kind of",
            "trap was compared; inconclusive: states that compared nothing",
            "",
        ]
        .map(str::to_owned),
    );
    let mut forms_lines = Vec::new();
    if let Some(f) = input.forms {
        summary.push(format!("instruction forms in the game: {} ({} instructions); tested directly: {} ({} instructions)", f.forms, f.instructions, f.tested, f.tested_instructions));
        for (reason, list) in &f.skipped {
            summary.push(format!("  not tested directly, {reason}: {} forms, {} instructions", list.len(), list.iter().map(|e| e.1).sum::<usize>()));
            forms_lines.push(format!("{reason}:"));
            let mut sorted: Vec<&(String, usize)> = list.iter().collect();
            sorted.sort_by_key(|e| std::cmp::Reverse(e.1));
            let shown: Vec<String> = sorted.iter().map(|(g, c)| format!("{g} ({c})")).collect();
            forms_lines.push(format!("    {}", shown.join(", ")));
        }
        summary.push(String::new());
    }
    let mut untested_lines = Vec::new();
    if !input.untested.is_empty() {
        // A function without a test of its own is tested only if a test that ran
        // contains it as a callee.
        let reached: BTreeSet<(&str, u32)> = tests.iter().filter(|t| has(t)).flat_map(|t| t.functions.iter().copied()).collect();
        let mut untested: Vec<(&(&str, u32), &String)> = input.untested.iter().filter(|(k, _)| !reached.contains(k)).map(|(k, w)| (k, w)).collect();
        summary.push(format!(
            "functions without a test of their own: {}; in the call tree of a tested function: {}; not tested: {}",
            input.untested.len(),
            input.untested.len() - untested.len(),
            untested.len()
        ));
        if !untested.is_empty() {
            let mut whys: BTreeMap<&str, usize> = BTreeMap::new();
            for (_, w) in &untested {
                *whys.entry(w).or_default() += 1;
            }
            let shown: Vec<String> = whys.iter().map(|(w, n)| format!("{w} ({n})")).collect();
            summary.push(format!("  not tested: {}", shown.join(", ")));
            untested_lines.push("functions not tested:".to_owned());
            untested.sort();
            untested_lines.extend(untested.iter().map(|((exe, va), why)| format!("    {exe}:{va:08x}: {why}")));
        }
        summary.push(String::new());
    }
    let expected = if warnings.expected.is_empty() {
        "none".to_owned()
    } else {
        warnings.expected.iter().map(|(w, n)| format!("{w} ({n})")).collect::<Vec<_>>().join(", ")
    };
    summary.push(format!("lifter warnings: {expected}; unexpected: {}", warnings.unexpected.len()));
    for (w, users) in warnings.unexpected.iter().take(20) {
        let mut s = format!("  unexpected lifter warning: {w}");
        if let Some(u) = users.first() {
            let _ = write!(s, " (in {} tests, such as [{}] {} | {})", users.len(), u.suite, u.group, u.desc);
        }
        summary.push(s);
    }
    if warnings.unexpected.len() > 20 {
        summary.push(format!("  ... {} more", warnings.unexpected.len() - 20));
    }
    summary.push(String::new());
    if missing != 0 {
        summary.push(format!("tests without a result (driver crash?): {missing}"));
    }
    for (kn, n) in &miscounted {
        summary.push(format!("known difference in {n} states, recorded {} for the default run (known.rs): {}", kn.states.recorded(), kn.pattern));
    }
    for kn in KNOWN.iter().chain(civ3_gen::known::ALSO) {
        if let civ3_gen::known::Count::Unset { recorded, why } = &kn.states
            && tests.iter().any(|t| t.known.or_else(|| t.also.first().copied()).is_some_and(|k| k.pattern == kn.pattern)) {
            let n = known_states.get(kn.pattern).copied().unwrap_or(0);
            summary.push(format!("known difference in {n} states (previous sample {recorded}, count not invariant): {} -- {why}", kn.pattern));
        }
    }
    for (g, n) in uncompared_groups.iter().take(20) {
        summary.push(format!("{n} states the original does not run to its end: [overrides] {g} (states that no game makes; see where the original stopped below)"));
    }
    if uncompared_groups.len() > 20 {
        summary.push(format!("  ... {} more", uncompared_groups.len() - 20));
    }
    if !uncompared_groups.is_empty() {
        summary.push("  the policy (tools/tester/README.md, \"Reachable states\"): the states the game can reach, which the original runs to their end".to_owned());
    }
    summary.push(format!("overrides states the original does not run to its end: {} in {} groups", by_group.values().sum::<u64>(), uncompared_groups.len()));
    let findings = range_findings(input);
    let (ranges_summary, ranges_lines, unrecorded_failing) = ranges_report(input, &findings);
    summary.extend(ranges_summary);
    let mut ranges_counts: Vec<(&String, &u32)> = findings.states.iter().collect();
    ranges_counts.sort();
    for (g, n) in ranges_counts.iter().take(20) {
        summary.push(format!("{n} states with values outside the real games': [overrides] {g}"));
    }
    if ranges_counts.len() > 20 {
        summary.push(format!("  ... {} more", ranges_counts.len() - 20));
    }
    let causes_text = |g: &str, skip_alike: bool| -> String {
        fill_causes.get(g).map_or(Vec::new(), |c| c.iter().filter(|(k, _)| !skip_alike || !matches!(**k, "copy" | "masked")).map(|(k, n)| format!("{k} {n}")).collect::<Vec<_>>()).join(", ")
    };
    if any_fills {
        for (g, c) in fill_groups.iter().take(20) {
            summary.push(format!("{} states whose outcome depends on the bytes they do not write: [overrides] {g} ({}; see where below)", c[1], causes_text(g, true)));
        }
        if fill_groups.len() > 20 {
            summary.push(format!("  ... {} more", fill_groups.len() - 20));
        }
        let sum = |k: usize| by_fill_group.values().map(|c| c[k]).sum::<u64>();
        summary.push(format!(
            "overrides states run again with another fill: {}; whose outcome depends on it: {} in {} groups; that differ only in copies of it: {}; only in the bits of new heap memory that the heap audit's masked readers keep (heap-reads.toml), or in a stack byte's copy that nothing reads (stack-reads.toml): {}; exact known departures: {}",
            sum(0),
            sum(1),
            fill_groups.len(),
            sum(2),
            sum(3),
            sum(4)
        ));
    }
    let mut coverage_detail = Vec::new();
    let mut under_floor = 0;
    let mut stale_exceptions = 0;
    let mut stubs_lines = Vec::new();
    if on_overrides {
        let rows = function_coverage(input);
        let listed = coverage::exceptions();
        let (cov_summary, detail) = coverage_lines(&rows, &listed);
        coverage_detail = detail;
        summary.extend(cov_summary);
        // Those that wait for a world, which the shadow check and the golden master
        // check meanwhile: listed, so that the gap shows.
        summary.push(format!("hand-written functions without a world yet (untested in overrides.toml): {}", input.untested_overrides.len()));
        let (stubs_line, lines) = stubs_report(input);
        summary.push(stubs_line);
        stubs_lines = lines;
        // A listed function's blocks but those its entry excuses reach the floor, and a
        // state that reaches an excused block, or an excused address that is no block
        // of the function, makes the entry wrong.
        let mut wrong = Vec::new();
        for r in &rows {
            if let Some(e) = listed.get(r.name.as_str()) {
                let excused: BTreeSet<u32> = e.blocks.iter().copied().collect();
                let none: Vec<String> = excused.iter().filter(|a| !r.blocks.contains(a)).map(|a| format!("{a:08x}")).collect();
                if !none.is_empty() {
                    wrong.push(format!("coverage.EXCEPTIONS excuses addresses of {} that start none of its blocks: {}", r.name, none.join(" ")));
                }
                let got: Vec<String> = excused.iter().filter(|a| r.blocks.contains(a) && !r.missed.contains(a)).map(|a| format!("{a:08x}")).collect();
                if !got.is_empty() {
                    wrong.push(format!("coverage.EXCEPTIONS excuses blocks of {} that its states reach: {}", r.name, got.join(" ")));
                }
            }
        }
        let share_of = |r: &CoverageRow| listed.get(r.name.as_str()).map_or(r.share, |e| coverage::share(r.reached, &r.blocks, &r.missed, e));
        let under: Vec<&CoverageRow> = rows.iter().filter(|r| r.share < coverage::FLOOR && share_of(r) < coverage::FLOOR).collect();
        under_floor = under.len();
        // A listed function that its states now take over the floor, or that no longer
        // has tests, is a stale entry (a filtered run has only some of a function's
        // tests).
        let mut stale = Vec::new();
        if args.filter.is_none() {
            let shares: HashMap<&str, f64> = rows.iter().map(|r| (r.name.as_str(), r.share)).collect();
            stale = coverage::all().filter(|e| shares.get(e.name).copied().unwrap_or(1.0) >= coverage::FLOOR).map(|e| e.name).collect();
        }
        for r in under.iter().take(40) {
            let what = if listed.contains_key(r.name.as_str()) { "of the blocks coverage::EXCEPTIONS does not excuse" } else { "of its original's blocks" };
            summary.push(format!(
                "[overrides] {} ({:08x}) reaches {} {what}, under the floor of {} (its states miss the original's paths; see the blocks never reached below)",
                r.name,
                r.va,
                pct(share_of(r), 0, 1),
                pct(coverage::FLOOR, 0, 0)
            ));
        }
        if under.len() > 40 {
            summary.push(format!("  ... {} more", under.len() - 40));
        }
        for n in &stale {
            summary.push(format!("coverage.EXCEPTIONS lists {n}, which reaches the floor or has no test"));
        }
        stale_exceptions = stale.len() + wrong.len();
        summary.extend(wrong);
    }
    summary.push(format!(
        "failing groups: {}, groups with known differences: {} ({} states), groups that compared no state: {}",
        groups_fail.len(),
        groups_known.len(),
        known_states.values().sum::<u64>(),
        groups_none.len()
    ));

    let mut lines: Vec<String> = vec!["# Recompiler differential test report".to_owned(), String::new()];
    lines.extend(summary.iter().cloned());
    lines.push(String::new());
    lines.extend(forms_lines);
    lines.push(String::new());
    lines.extend(untested_lines);
    lines.push(String::new());
    for ((suite, g), ts) in &groups_known {
        let n: u64 = ts.iter().map(|t| counts(t).known as u64).sum();
        lines.push(format!("known: [{suite}] {g}: {}/{} tests, {n} states -- {}", ts.len(), groups_all[&(*suite, *g)], ts[0].known.or_else(|| ts[0].also.first().copied()).expect("a known difference's test").reason));
    }
    lines.push(String::new());
    if counts_of.first().is_some_and(|c| c.0 > 0) {
        lines.push("## overrides tests by their states that the original does not run to its end (README.md, \"Reachable states\")".to_owned());
        for (n, t) in &counts_of {
            if *n == 0 {
                break;
            }
            let c = counts(t);
            let all = c.pass + c.fail + c.trapped + c.inconclusive + c.known;
            lines.push(format!("  {} {:5} trapped {:5} inconcl. of {all:5}  {} | {}", pct(*n as f64 / all as f64, 6, 1), c.trapped, c.inconclusive, t.group, t.desc));
        }
        lines.push(String::new());
    }
    if !ranges_lines.is_empty() {
        lines.extend(ranges_lines);
        lines.push(String::new());
    }
    if !input.untested_overrides.is_empty() {
        lines.push("## overrides: the hand-written functions without a world yet (untested), which the shadow check and the golden master check meanwhile".to_owned());
        lines.extend(input.untested_overrides.iter().map(|(name, why)| format!("  {name}: {why}")));
        lines.push(String::new());
    }
    if !stubs_lines.is_empty() {
        lines.extend(stubs_lines);
        lines.push(String::new());
    }
    if !coverage_detail.is_empty() {
        lines.push(format!("## overrides: the originals' blocks the states reach under the reference, the least reached first (floor {}, coverage.rs)", pct(coverage::FLOOR, 0, 0)));
        lines.extend(coverage_detail);
        lines.push(String::new());
    }
    let skipped: BTreeMap<usize, &Vec<Skip>> = tests.iter().filter_map(|t| input.results.skipped.get(&(t.tid as u32)).map(|z| (t.tid, z))).collect();
    let fails: BTreeMap<usize, Vec<&Line>> = tests
        .iter()
        .filter_map(|t| {
            let f: Vec<&Line> = lines_of(t).iter().filter(|l| !l.known).collect();
            (!f.is_empty()).then_some((t.tid, f))
        })
        .collect();
    let sites = if on_overrides { answer_sites(tests, &fails, &skipped) } else { Vec::new() };
    if !sites.is_empty() {
        lines.push("## overrides: generic callbacks reached from calls whose callers read their results (generic_check), by the call's return address".to_owned());
        lines.extend(sites);
        lines.push(String::new());
    }
    if on_overrides && !skipped.is_empty() {
        lines.push("## overrides states not compared, by how and where the original stopped".to_owned());
        lines.extend(uncompared(tests, &skipped));
        lines.push(String::new());
    }
    if !fill_groups.is_empty() || by_fill_group.values().any(|c| c[2] != 0 || c[3] != 0 || c[4] != 0) {
        lines.push("## overrides tests by their states whose outcome depends on the bytes they do not write (README.md, \"Reachable states\")".to_owned());
        let mut sorted: Vec<(&&str, &[u64; 5])> = by_fill_group.iter().collect();
        sorted.sort_by_key(|(g, c)| (std::cmp::Reverse(c[1]), std::cmp::Reverse(c[2]), **g));
        for (g, c) in sorted {
            if c[1] == 0 && c[2] == 0 && c[3] == 0 && c[4] == 0 {
                continue;
            }
            let share = if c[0] != 0 { c[1] as f64 / c[0] as f64 } else { 0.0 };
            lines.push(format!("  {} {:5} failing {:5} copies only {:5} masked only {:5} known of {:5}  {g}  ({})", pct(share, 6, 1), c[1], c[2], c[3], c[4], c[0], causes_text(g, false)));
        }
        lines.push(String::new());
        lines.push("## overrides states whose outcome depends on the bytes they do not write, by what differs and where".to_owned());
        lines.extend(fill_sums(tests, &fill_lines, &namer));
        lines.push(String::new());
        lines.push("## the second fill's failing states".to_owned());
        for t in tests {
            if let Some(gs) = fill_lines.get(&t.tid) {
                for g in gs.iter().take(args.max_print) {
                    if g.cause != "copy" && g.cause != "masked" {
                        lines.push(format!("  {} | {}: {}", t.group, t.desc, namer.name(&fill_line_text(t.tid, g))));
                    }
                }
            }
        }
        lines.push(String::new());
    }
    if !warnings.unexpected.is_empty() {
        lines.push("## unexpected lifter warnings".to_owned());
        for (w, users) in &warnings.unexpected {
            lines.push(format!("  {w}"));
            for t in users.iter().take(3) {
                lines.push(format!("    test {}: [{}] {} | {}", t.tid, t.suite, t.group, t.desc));
            }
        }
        lines.push(String::new());
    }

    let funcs: HashMap<u32, &String> = input.funcs.iter().map(|(e, t)| (*e, t)).collect();
    let snippet = |lines: &mut Vec<String>, t: &Test| {
        lines.push(format!("    snippet @{:08x}:", t.snip.entry()));
        lines.extend(t.snip.lines.iter().map(|l| format!("      {l}")));
    };
    let lifted = |lines: &mut Vec<String>, t: &Test| {
        lines.push("    lifted:".to_owned());
        if let Some(text) = funcs.get(&(t.snip.entry() as u32)) {
            lines.extend(text.lines().map(|l| format!("      {l}")));
        }
        lines.push(String::new());
    };
    if !groups_fail.is_empty() || (args.all_failures && !groups_known.is_empty()) {
        lines.push("Failing states: what differs, as the compiled code's value / the reference's run of the original's, an address with the named global or tester's dword it is in".to_owned());
        lines.push(String::new());
    }
    let mut fail_detail: Vec<(&Key, &Vec<&Test>)> = groups_fail.iter().collect();
    fail_detail.sort_by_key(|(k, ts)| (std::cmp::Reverse(ts.len()), **k));
    let mut detail: Vec<(&str, &Key, &Vec<&Test>)> = fail_detail.iter().map(|(k, ts)| ("fail", *k, *ts)).collect();
    if args.all_failures {
        detail.extend(groups_known.iter().map(|(k, ts)| ("known", k, ts)));
    }
    for (what, (suite, g), ts) in &detail {
        let verb = if *what == "fail" { "fail" } else { "differ as known" };
        lines.push(format!("## [{suite}] {g}: {}/{} tests {verb}", ts.len(), groups_all[&(*suite, *g)]));
        for t in ts.iter().take(3) {
            let c = counts(t);
            lines.push(format!("### test {}: {}  ({} failing and {} known-difference states of {})", t.tid, t.desc, c.fail, c.known, c.pass + c.fail + c.known));
            if crash_ran(t, &c) != 0 {
                lines.push(format!("    {} states ran to their end, where the original is to crash on each", crash_ran(t, &c)));
            }
            if let Some(k) = t.known {
                lines.push(format!("    known difference: {}", k.reason));
            }
            for k in &t.also {
                lines.push(format!("    known difference besides: {}", k.reason));
            }
            snippet(&mut lines, t);
            let list = lines_of(t);
            let shown = list.iter().filter(|l| !l.known).take(args.max_print).chain(list.iter().filter(|l| l.known).take(args.max_print));
            for l in shown {
                let known = if l.known { " (known)" } else { "" };
                lines.push(format!("    state {}{known}:{}", l.state, namer.name(&l.fields[1..])));
                lines.push(format!("      in: {}", state_str(&regenerate_state(t, l.state as usize, args.seed))));
            }
        }
        lifted(&mut lines, ts[0]);
    }
    let mut none: Vec<(&Key, &Vec<&Test>)> = groups_none.iter().collect();
    none.sort_by_key(|(k, ts)| (std::cmp::Reverse(ts.len()), **k));
    for ((suite, g), ts) in &none {
        lines.push(format!("## [{suite}] {g}: {}/{} tests compared no state", ts.len(), groups_all[&(*suite, *g)]));
        for t in ts.iter().take(3) {
            let c = counts(t);
            lines.push(format!("### test {}: {}  ({} states trapped on both sides, {} inconclusive)", t.tid, t.desc, c.trapped, c.inconclusive));
            snippet(&mut lines, t);
            if let Some(zs) = skipped.get(&t.tid) {
                for z in zs.iter().take(args.max_print) {
                    let why = if z.trapped { "trapped" } else { "inconclusive" };
                    lines.push(format!("    state {}: {why} status={}/{} fault={:x}/{:x} eip={:x}", z.state, z.lifted, z.reference, z.lifted_fault, z.reference_fault, z.eip));
                    lines.push(format!("      in: {}", state_str(&regenerate_state(t, z.state as usize, args.seed))));
                }
            }
        }
        lifted(&mut lines, ts[0]);
    }
    let mut text = lines.join("\n");
    text.push('\n');
    std::fs::write(path, text).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    println!("{}", summary.join("\n"));
    let shown: Vec<String> = detail
        .iter()
        .filter(|(what, _, _)| *what == "fail")
        .map(|(_, (s, g), ts)| format!("  FAIL [{s}] {g}: {}/{} tests", ts.len(), groups_all[&(*s, *g)]))
        .chain(none.iter().map(|((s, g), ts)| format!("  NONE [{s}] {g}: {}/{} tests", ts.len(), groups_all[&(*s, *g)])))
        .collect();
    for line in shown.iter().take(40) {
        println!("{line}");
    }
    if shown.len() > 40 {
        println!("  ... {} more", shown.len() - 40);
    }
    println!("report: {}", path.display());
    let bad = !groups_fail.is_empty()
        || !groups_none.is_empty()
        || !uncompared_groups.is_empty()
        || !fill_groups.is_empty()
        || missing != 0
        || !miscounted.is_empty()
        || !warnings.unexpected.is_empty()
        || under_floor != 0
        || stale_exceptions != 0
        || !findings.states.is_empty()
        || unrecorded_failing != 0;
    bad as i32
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn floats_in_shortest_digits() {
        for (v, want) in [
            (1e16, "1e+16"),
            (1e-5, "1e-05"),
            (0.0001, "0.0001"),
            (1.0, "1.0"),
            (-0.0, "-0.0"),
            (5e-324, "5e-324"),
            (1.7976931348623157e308, "1.7976931348623157e+308"),
            (1234567890123456.0, "1234567890123456.0"),
            (-7.308974888682092e-08, "-7.308974888682092e-08"),
            (f64::INFINITY, "inf"),
            (f64::NAN, "nan"),
        ] {
            assert_eq!(float_text(v), want);
        }
    }

    #[test]
    fn percents_right_aligned() {
        assert_eq!(pct(0.8, 0, 0), "80%");
        assert_eq!(pct(0.5, 6, 1), " 50.0%");
        assert_eq!(pct(1.0, 6, 1), "100.0%");
        assert_eq!(pct(0.12345, 6, 1), " 12.3%");
    }
}
