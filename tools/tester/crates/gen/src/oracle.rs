//! The proof of equivalence with the Python generators (recomp/tests/oracle.py):
//! the same digests of the same bytes, and the comparison of two such dumps.

use crate::build::{par_map, Assembled};
use crate::harness::*;
use crate::state::State;
use sha2::{Digest, Sha256};
use std::fmt::Write as _;
use std::path::Path;

fn hex(b: &[u8]) -> String {
    let mut s = String::with_capacity(2 * b.len());
    for x in b {
        write!(s, "{x:02x}").unwrap();
    }
    s
}

/// The state's canonical bytes: its wire records, and what ranges.check found.
pub fn state_bytes(st: &State, out: &mut Vec<u8>) {
    out.clear();
    st.encode(out);
    for (input, why, edge) in &st.ranges {
        out.extend_from_slice(format!("R {input}\t{why}\t{}\n", *edge as u8).as_bytes());
    }
}

fn head_lines(t: &Test, tests: &[Test], a: &Assembled, masked: &[i64]) -> Vec<String> {
    let mut head = t.head(&a.symbols);
    if t.suite == "overrides" && !t.desc.starts_with("hand-written ") {
        let places: Vec<String> = masked_readers(t, masked).iter().map(|a| format!(" {a:x}")).collect();
        head.push(format!("Z{}", places.concat()));
    }
    for v in &t.variants {
        let v = &tests[*v];
        let pairs: Vec<String> = v.redirect.iter().map(|(x, y)| format!("{:x} {:x}", x.entry(), y.entry())).collect();
        head.push(format!("D {:x} {}", v.tid, pairs.join(" ")));
        if let Some(k) = v.known {
            head.extend(crate::known::spec_lines(&k.allow, &v.places, &copies_of(&t.snip)));
        }
    }
    head
}

fn digest_test(t: &Test, tests: &[Test], a: &Assembled, masked: &[i64], nstates: usize, seed: i64, out: &mut Vec<u8>) -> usize {
    let snip = Sha256::digest(t.snip.lines.join("\n").as_bytes());
    let head = Sha256::digest(head_lines(t, tests, a, masked).join("\n").as_bytes());
    let (_, end) = t.state_counts(nstates);
    let end = if t.variant_of.is_some() { 0 } else { end };
    out.extend_from_slice(format!("T {:x}\t{}\t{}\t{}\t{}\t{}\t{end:x}\n", t.tid, t.suite, t.group, t.desc, hex(&snip), hex(&head)).as_bytes());
    if end == 0 {
        return 0;
    }
    let mut states = t.states(seed, nstates);
    let mut wire = Vec::with_capacity(4096);
    while let Some(st) = states.next() {
        state_bytes(st, &mut wire);
        out.extend_from_slice(&Sha256::digest(&wire));
    }
    end
}

/// Writes the run's digests to `path`; the states digested.
pub fn write_digests(tests: &[Test], a: &Assembled, masked: &[i64], nstates: usize, seed: i64, jobs: usize, path: &Path) -> usize {
    const PART: usize = 64;
    let parts = tests.len().div_ceil(PART);
    let done = par_map(parts, jobs, |p| {
        let mut out = Vec::with_capacity(1 << 20);
        let mut states = 0;
        for t in &tests[p * PART..((p + 1) * PART).min(tests.len())] {
            states += digest_test(t, tests, a, masked, nstates, seed, &mut out);
        }
        (out, states)
    });
    let mut file = Vec::with_capacity(done.iter().map(|d| d.0.len()).sum());
    let mut states = 0;
    for (out, n) in &done {
        file.extend_from_slice(out);
        states += n;
    }
    std::fs::write(path, file).unwrap();
    states
}

/// Generation alone: how fast the states come, with nothing done with them
/// but reading their first write's length, so that they are not optimised out.
pub fn make_all_states(tests: &[Test], nstates: usize, seed: i64, jobs: usize) -> (usize, u64, usize) {
    let done = par_map(tests.len(), jobs, |k| {
        let t = &tests[k];
        // A variant runs on its test's states.
        if t.variant_of.is_some() {
            return (0, 0, 0);
        }
        let mut states = t.states(seed, nstates);
        let (mut n, mut sum, mut found) = (0usize, 0u64, 0usize);
        while let Some(st) = states.next() {
            n += 1;
            sum = sum.wrapping_add(st.seed);
            found += st.ranges.len();
        }
        (n, sum, found)
    });
    done.iter().fold((0, 0, 0), |a, d| (a.0 + d.0, a.1.wrapping_add(d.1), a.2 + d.2))
}

/// The wire bytes of one state of a test.
pub fn dump_state(t: &Test, k: usize, nstates: usize, seed: i64, path: &Path) {
    let mut states = t.states(seed, nstates);
    let mut wire = Vec::new();
    while states.index() <= k {
        state_bytes(states.next().expect("no such state"), &mut wire);
    }
    std::fs::write(path, wire).unwrap();
}

struct Entry<'a> {
    line: &'a str,
    states: &'a [u8],
}

fn entries(data: &[u8]) -> Vec<Entry<'_>> {
    let mut out = Vec::new();
    let mut at = 0;
    while at < data.len() {
        let eol = at + data[at..].iter().position(|b| *b == b'\n').unwrap();
        let line = std::str::from_utf8(&data[at..eol]).unwrap();
        let n = usize::from_str_radix(line.rsplit('\t').next().unwrap(), 16).unwrap();
        at = eol + 1;
        out.push(Entry { line, states: &data[at..at + 32 * n] });
        at += 32 * n;
    }
    out
}

/// Compares two digest dumps; the number of tests that differ. Reports the
/// first difference, with how to get both sides' bytes of a state.
pub fn compare(a_path: &Path, b_path: &Path) -> usize {
    let (a, b) = (std::fs::read(a_path).unwrap(), std::fs::read(b_path).unwrap());
    let (a, b) = (entries(&a), entries(&b));
    let (mut bad, mut states) = (0, 0usize);
    println!("{} and {} tests", a.len(), b.len());
    for (k, (x, y)) in a.iter().zip(b.iter()).enumerate() {
        states += x.states.len() / 32;
        if x.line == y.line && x.states == y.states {
            continue;
        }
        bad += 1;
        if bad > 1 {
            continue;
        }
        println!("first difference: test {k:x}");
        if x.line != y.line {
            println!("  a: {}\n  b: {}", x.line, y.line);
        } else {
            println!("  {}", x.line);
        }
        if let Some(s) = x.states.chunks(32).zip(y.states.chunks(32)).position(|(p, q)| p != q) {
            println!("  first state that differs: {s:x}: of {}", x.states.len() / 32);
            println!("  DIFFTEST_ORACLE_STATE={k:x}:{s:x} on the Python side, --dump-state {k:x}:{s:x} on this one,");
            println!("  then civ3-gen diff-state <python file> <rust file>");
        }
    }
    if a.len() != b.len() {
        bad += 1;
        println!("the dumps hold different numbers of tests");
    }
    println!("{states} states compared, {bad} tests differ");
    bad
}

/// The records of a state's wire bytes: a line, with its write's bytes.
fn records(data: &[u8]) -> Vec<(String, &[u8])> {
    let mut out = Vec::new();
    let mut at = 0;
    while at < data.len() {
        let eol = at + data[at..].iter().position(|b| *b == b'\n').unwrap();
        let line = String::from_utf8_lossy(&data[at..eol]).into_owned();
        at = eol + 1;
        let mut payload: &[u8] = &[];
        if line.starts_with("W ") {
            let n = usize::from_str_radix(line.rsplit(' ').next().unwrap(), 16).unwrap();
            payload = &data[at..at + n];
            at += n;
        }
        out.push((line, payload));
    }
    out
}

/// The first record in which two states' bytes differ.
pub fn diff_state(a_path: &Path, b_path: &Path) -> bool {
    let (a, b) = (std::fs::read(a_path).unwrap(), std::fs::read(b_path).unwrap());
    let (x, y) = (records(&a), records(&b));
    let show = |r: Option<&(String, &[u8])>| match r {
        Some((line, payload)) => format!("{line} {}", hex(payload)),
        None => "(none)".to_owned(),
    };
    for k in 0..x.len().max(y.len()) {
        if x.get(k) != y.get(k) {
            println!("record {k}:\n  a: {}\n  b: {}", show(x.get(k)), show(y.get(k)));
            return true;
        }
    }
    println!("the same {} records", x.len());
    false
}
