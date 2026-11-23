//! A made test as the driver takes it: the same that its spec lines say
//! (Test::head, known::spec_lines), which `--keep-specs` checks against these.

use civ3_engine::spec;
use civ3_gen::harness::{self as h, Test};
use civ3_gen::known;
use std::collections::HashMap;
use std::fmt::Write;

use civ3_gen::harness::M32;

const REG_NAMES: [&str; 8] = h::REG_NAMES;

/// The copies of game functions of all the tests, as the driver's run of them will have
/// them (driver_test); None if two of them overlap.
pub fn zones(tests: &[Test]) -> Option<Vec<civ3_engine::dbt::context::Zone>> {
    let mut seen = std::collections::BTreeMap::new();
    for t in tests.iter().filter(|t| t.keeps.is_some()) {
        for s in h::copies_of(&t.snip) {
            let (_, entry_off, size) = s.copy_of.unwrap();
            seen.insert(((s.entry() - entry_off) as u32, size as u32), s.entry() as u32);
        }
    }
    let zones: Vec<civ3_engine::dbt::context::Zone> =
        seen.into_iter().map(|((base, size), entry)| civ3_engine::dbt::context::Zone { base, size, entry }).collect();
    zones.windows(2).all(|z| z[0].base + z[0].size <= z[1].base).then_some(zones)
}

fn reg_index(name: &str) -> u32 {
    REG_NAMES.iter().position(|r| *r == name).unwrap_or_else(|| panic!("no register {name}")) as u32
}

/// The allowance of a known difference, in a test with these places and copies.
/// The ALSO entries' allowances, which hold where their own conditions do (known::ALSO).
fn guards(also: &[&'static known::Known], places: &HashMap<String, i64>, copies: &[h::Snip]) -> Vec<spec::Allow> {
    also.iter()
        .filter(|k| known::also_possible(&k.allow, copies))
        .map(|k| {
            known::validate_also(&k.allow);
            let mut a = allow(&known::Allow { when: &[], ..k.allow }, places, copies);
            for r in k.allow.when.iter().filter(|r| known::ran_possible(r, copies)) {
                for (all, starts, none) in known::ran_choices(r, copies) {
                    a.when.push(spec::Ran {
                        all: all.iter().map(|x| *x as u32).collect(),
                        none: none.iter().map(|x| *x as u32).collect(),
                        starts: starts.iter().map(|x| *x as u32).collect(),
                    });
                }
            }
            a
        })
        .collect()
}

fn allow(a: &known::Allow, places: &HashMap<String, i64>, copies: &[h::Snip]) -> spec::Allow {
    known::validate_fill(a);
    let mut out = spec::Allow { kinds: a.kinds as u32, fsw: a.fsw as u16, known_fill: a.known_fill, ..Default::default() };
    out.fill_stores = a.fill_stores.iter().flat_map(|pc| known::relocated(*pc, copies)).map(|pc| pc as u32).collect();
    assert!(a.fill_stores.is_empty() || !out.fill_stores.is_empty(), "no copy of a known fill's stores");
    out.st = a.st.iter().map(|t| spec::Tol { mode: known::mode(t.mode) as u32, st: t.st as u32, n: t.ulps as u32 }).collect();
    out.mem = a.mem.iter().map(|(addr, ulps)| spec::MemTol { addr: *addr as u32, n: *ulps as u32 }).collect();
    out.regs = a.regs.iter().map(|r| 1u32 << reg_index(r)).sum();
    for (reg, bits) in a.reg_bits {
        out.reg_bits[reg_index(reg) as usize] = *bits as u32;
    }
    out.initial = a
        .initial
        .iter()
        .map(|c| {
            let (reg, pointer_offset, indirect) = match c.base {
                known::InitialBase::Field(reg, offset) => (reg_index(reg), (offset & M32) as u32, true),
                known::InitialBase::Reg(reg) => (reg_index(reg), 0, false),
            };
            spec::InitialBytes { reg, pointer_offset, offset: (c.offset & M32) as u32, indirect, absolute: false, bytes: c.data.to_vec(), within: None }
        })
        .collect();
    for w in a.within {
        let at = *places.get(w.global).unwrap_or_else(|| panic!("a known range of {}, which the test has no place of", w.global));
        out.initial.push(spec::InitialBytes {
            reg: 0,
            pointer_offset: 0,
            offset: (at & M32) as u32,
            indirect: false,
            absolute: true,
            bytes: Vec::new(),
            within: Some(((w.lo & M32) as u32, (w.hi & M32) as u32)),
        });
    }
    for r in a.ranges {
        let (base, at, at_off) = match r.base {
            known::Base::Zero => (spec::RangeBase::Absolute, 0, 0),
            known::Base::Field(reg, offset) => (spec::RangeBase::RegPtr, reg_index(reg), offset as u32),
            known::Base::At(at) => (spec::RangeBase::Ptr, at as u32, 0),
            known::Base::Vtable(global) => match places.get(global) {
                // A test without the global has no such object.
                None => continue,
                Some(at) => (spec::RangeBase::Object, *at as u32, 0),
            },
            known::Base::Items(global, item_base) => match places.get(global) {
                None => continue,
                Some(at) => (spec::RangeBase::Items, *at as u32, item_base as u32),
            },
            known::Base::Elements(name, size) => match places.get(name) {
                Some(at) => (spec::RangeBase::Elements, *at as u32, size as u32),
                None if civ3_gen::harness::REG_NAMES.contains(&name) => (spec::RangeBase::RegElements, reg_index(name), size as u32),
                None => continue,
            },
            known::Base::FieldElements(reg, vector, size) => {
                out.ranges.push(spec::MemRange {
                    base: spec::RangeBase::RegElements,
                    at: reg_index(reg),
                    at_off: size as u32,
                    offset: (r.offset & M32) as u32,
                    size: r.size as u32,
                    vector_off: vector as u32,
                });
                continue;
            }
            known::Base::Reg(reg) => (spec::RangeBase::Reg, reg_index(reg), 0),
        };
        out.ranges.push(spec::MemRange { base, at, at_off, offset: (r.offset & M32) as u32, size: r.size as u32, vector_off: 0 });
    }
    if a.stub_traces {
        for (base, at, offset, size) in known::stub_trace_ranges() {
            let base = if base { spec::RangeBase::Ptr } else { spec::RangeBase::Absolute };
            out.ranges.push(spec::MemRange { base, at: at as u32, at_off: 0, offset: (offset & M32) as u32, size: size as u32, vector_off: 0 });
        }
    }
    for r in a.when {
        for (all, starts, none) in known::ran_choices(r, copies) {
            out.when.push(spec::Ran {
                all: all.iter().map(|x| *x as u32).collect(),
                none: none.iter().map(|x| *x as u32).collect(),
                starts: starts.iter().map(|x| *x as u32).collect(),
            });
        }
    }
    for c in a.calls {
        out.calls.header = known::LOG_COUNT as u32;
        out.calls.size = known::LOG_SIZE as u32;
        out.calls.records.push(known::call_words(c, places).iter().map(|w| *w as u32).collect());
    }
    out
}

/// The driver's test of `t`, whose variants are in `tests`. `masked` are the heap
/// audit's masked readers, in game addresses.
pub fn driver_test(t: &Test, tests: &[Test], symbols: &HashMap<String, u32>, masked: &[i64], stores: &[(u32, (u32, u32))], nstates: usize) -> spec::Test {
    let mut d = spec::Test::new();
    d.entry = t.snip.entry() as u32;
    d.opts = (t.opts | if t.traps { h::OPT_TRAPS } else { 0 } | if t.suite == "overrides" { h::OPT_COVER } else { 0 }) as u32;
    d.masks = t.masks.iter().filter(|(_, m)| **m != M32).map(|(a, m)| (*a as u32, *m as u32)).collect();
    for (r, m) in &t.gpr_masks {
        d.gpr_mask[(*r & 7) as usize] = *m as u32;
    }
    d.sw_mask = t.sw_mask as u16;
    if !t.ret_label.is_empty() {
        d.ret_addr = symbols[&t.ret_label];
        d.ret_slot = (h::ESP0 - civ3_gen::templates::ESP_SHIFT) as u32;
    }
    if let Some((lo, hi)) = t.dead {
        d.dead_lo = lo as u32;
        d.dead_hi = hi as u32;
        d.dead_writers = t.keeps.is_some();
    }
    let copies = h::copies_of(&t.snip);
    if let Some(keeps) = &t.keeps {
        for s in &copies {
            let (lo, entry_off, size) = s.copy_of.unwrap();
            let (end, kept, all) = match keeps.get(&(lo + entry_off)) {
                None => (0, Vec::new(), true),
                Some((end, list)) => (*end, list.iter().map(|(o, n)| (*o as i32, *n as u32)).collect(), false),
            };
            d.copies.push(spec::Copy { base: (s.entry() - entry_off) as u32, size: size as u32, game: lo as u32, entry: s.entry() as u32, end: end as i32, all, keeps: kept });
        }
    }
    let mut first_allow = t.known.map_or_else(spec::Allow::default, |k| allow(&k.allow, &t.places, &copies));
    first_allow.guards = guards(&t.also, &t.places, &copies);
    d.variants.push(spec::Variant { id: t.tid as u32, redirect: Vec::new(), allow: first_allow, sw_mask: t.sw_mask as u16 });
    if let Some((blocks, seconds)) = t.limits {
        d.max_blocks = blocks as u64;
        d.max_seconds = seconds;
    }
    // Only where the test's own lifted code is the original's: a dedicated test
    // of the hand-written side runs the hand-written functions themselves.
    if t.suite == "overrides" && !t.desc.starts_with("hand-written ") {
        d.fill_check = true;
        d.masked = h::masked_readers(t, masked).iter().map(|a| *a as u32).collect();
        d.copied_stores = copied_stores(t, stores);
    }
    for v in &t.variants {
        let v = &tests[*v];
        d.variants.push(spec::Variant {
            id: v.tid as u32,
            redirect: v.redirect.iter().flat_map(|(a, b)| [a.entry() as u32, b.entry() as u32]).collect(),
            allow: spec::Allow {
                guards: guards(&v.also, &v.places, &copies),
                ..v.known.map_or_else(spec::Allow::default, |k| allow(&k.allow, &v.places, &copies))
            },
            sw_mask: v.sw_mask as u16,
        });
    }
    if t.reserve != 0 {
        d.reserve = t.state_counts(nstates).0;
    }
    d
}

/// A test's spec lines before its states: what Build.write_spec writes.
pub fn head_lines(t: &Test, tests: &[Test], symbols: &HashMap<String, u32>, masked: &[i64], stores: &[(u32, (u32, u32))]) -> Vec<String> {
    let mut head = t.head(symbols);
    head[0] = format!("T {:x} {}", t.tid, &head[0][2..]);
    if t.suite == "overrides" && !t.desc.starts_with("hand-written ") {
        let mut z = "Z".to_owned();
        for a in h::masked_readers(t, masked) {
            let _ = write!(z, " {a:x}");
        }
        head.push(z);
        for (eip, off, size) in copied_stores(t, stores) {
            head.push(format!("H {eip:x} {off:x} {size:x}"));
        }
    }
    let copies = h::copies_of(&t.snip);
    for v in &t.variants {
        let v = &tests[*v];
        let pairs: Vec<String> = v.redirect.iter().map(|(a, b)| format!("{:x} {:x}", a.entry(), b.entry())).collect();
        head.push(format!("D {:x} {}", v.tid, pairs.join(" ")));
        if v.sw_mask != t.sw_mask {
            head.push(format!("C {:x}", v.sw_mask));
        }
        if let Some(k) = v.known {
            head.extend(known::spec_lines(&k.allow, &v.places, &copies));
        }
        for k in &v.also {
            head.extend(known::guard_lines(&k.allow, &v.places, &copies));
        }
    }
    head
}

/// What the driver makes of the lines: for `--keep-specs`, to check `driver_test`.
pub fn from_lines(head: &[String]) -> spec::Test {
    let mut d = spec::Test::new();
    for line in head {
        let f: Vec<&str> = line.split_ascii_whitespace().collect();
        let (tag, f) = (f[0], &f[1..]);
        if tag == "T" {
            d.variants.push(spec::Variant { id: spec::hx(f[0]) as u32, ..Default::default() });
            d.entry = spec::hx(f[1]) as u32;
            d.opts = spec::hx(f[2]) as u32;
        } else {
            spec::head_line(&mut d, tag, f, line);
        }
    }
    d
}

/// The audit's stores in every relocated copy, as the readers are in Z lines.
fn copied_stores(t: &Test, stores: &[(u32, (u32, u32))]) -> Vec<(u32, u32, u32)> {
    let mut out = Vec::new();
    for copy in h::copies_of(&t.snip) {
        let (lo, entry_off, size) = copy.copy_of.unwrap();
        for &(eip, (off, n)) in stores {
            if lo <= eip as i64 && (eip as i64) < lo + size {
                out.push(((copy.entry() - entry_off + eip as i64 - lo) as u32, off, n));
            }
        }
    }
    out
}
