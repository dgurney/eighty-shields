//! The record of real games' values and the check against it. A
//! test's record here is one session's, in the file's format.

use super::*;
use civ3_gen::harness::{DATA, game_place};
use civ3_gen::pack::pack;
use civ3_gen::random::Random;
use civ3_gen::state::{State, Where};

#[derive(Clone, Default)]
struct F {
    name: &'static str,
    kind: u8,
    size: i64,
    offset: i64,
    n: u64,
    dims: Vec<(i64, i64)>,
    addresses: Option<u64>,
    nulls: Option<u64>,
    lo: Option<i64>,
    hi: Option<i64>,
}

fn int(name: &'static str, offset: i64, lo: i64, hi: i64) -> F {
    F { name, kind: b'i', size: 4, offset, n: 1, lo: Some(lo), hi: Some(hi), ..F::default() }
}

fn number(name: &'static str, offset: i64) -> F {
    F { name, kind: b'u', size: 4, offset, n: 1, lo: Some(0), hi: Some(0), ..F::default() }
}

fn pointer(name: &'static str, offset: i64) -> F {
    F { name, kind: b'p', size: 4, offset, n: 1, nulls: Some(0), ..F::default() }
}

#[derive(Default)]
struct B {
    name: &'static str,
    parent: &'static str,
    kind: u8,
    addr: i64,
    offset: i64,
    size: i64,
    dims: Vec<(i64, i64)>,
    fields: Vec<F>,
}

fn root(name: &'static str, addr: i64, size: i64, fields: Vec<F>) -> B {
    B { name, kind: b'r', addr, size, fields, ..B::default() }
}

#[derive(Default)]
struct I {
    name: &'static str,
    n: u64,
    nulls: u64,
    pointers: u64,
    scalars: u64,
    // The least and greatest of the scalars, as the recorder writes them: signed
    // numbers of the input's size.
    lo: Option<i64>,
    hi: Option<i64>,
    pointees: Vec<(&'static str, u64)>,
    source: u32,
}

/// One record's bytes in ranges.bin's format (record.rs), its names sorted as the file's.
fn bytes(mut bases: Vec<B>, inputs: Vec<I>) -> Vec<u8> {
    fn u(out: &mut Vec<u8>, mut v: u64) {
        while v >= 0x80 {
            out.push(v as u8 | 0x80);
            v >>= 7;
        }
        out.push(v as u8);
    }
    fn s(out: &mut Vec<u8>, v: i64) {
        u(out, ((v << 1) ^ (v >> 63)) as u64);
    }
    fn dims(out: &mut Vec<u8>, d: &[(i64, i64)]) {
        u(out, d.len() as u64);
        for (stride, count) in d {
            s(out, *stride);
            s(out, *count);
        }
    }
    bases.sort_by_key(|b| b.name);
    let mut strings: Vec<&str> = vec!["", "Civ3Conquests.exe"];
    for b in &bases {
        strings.push(b.name);
        strings.push(b.parent);
        strings.extend(b.fields.iter().map(|f| f.name));
    }
    for i in &inputs {
        strings.push(i.name);
        strings.extend(i.pointees.iter().map(|p| p.0));
    }
    let id = |text: &str| strings.iter().position(|x| *x == text).unwrap() as u64;
    let mut out = Vec::new();
    u(&mut out, strings.len() as u64);
    for text in &strings {
        u(&mut out, text.len() as u64);
        out.extend_from_slice(text.as_bytes());
    }
    u(&mut out, id(""));
    for walks_calls_sessions in [1, 3, 1] {
        u(&mut out, walks_calls_sessions);
    }
    u(&mut out, bases.len() as u64);
    for b in &bases {
        u(&mut out, id(b.name));
        u(&mut out, id(b.parent));
        out.push(b.kind);
        s(&mut out, b.addr);
        u(&mut out, 1);
        s(&mut out, b.offset);
        s(&mut out, b.size);
        dims(&mut out, &b.dims);
        u(&mut out, b.fields.len() as u64);
        for f in &b.fields {
            u(&mut out, id(f.name));
            out.push(f.kind);
            s(&mut out, f.size);
            s(&mut out, f.offset);
            u(&mut out, f.n);
            dims(&mut out, &f.dims);
            let flags = f.addresses.is_some() as u8 | (f.nulls.is_some() as u8) << 1 | (f.lo.is_some() as u8) << 3 | (f.hi.is_some() as u8) << 4;
            out.push(flags);
            for v in [f.addresses, f.nulls].into_iter().flatten() {
                u(&mut out, v);
            }
            for v in [f.lo, f.hi].into_iter().flatten() {
                s(&mut out, v);
            }
        }
    }
    u(&mut out, !inputs.is_empty() as u64);
    if !inputs.is_empty() {
        u(&mut out, id("Civ3Conquests.exe"));
        u(&mut out, F_ENTRY);
        u(&mut out, 3);
        u(&mut out, inputs.len() as u64);
        for i in &inputs {
            match i.name.strip_prefix("g:") {
                Some(_) => {
                    // The only global of the fixture's keys.
                    out.push(1);
                    u(&mut out, GUARD);
                    u(&mut out, 0);
                }
                None => {
                    out.push(0);
                    u(&mut out, id(i.name));
                }
            }
            for v in [i.n, i.nulls, i.pointers, i.scalars] {
                u(&mut out, v);
            }
            out.push(i.lo.is_some() as u8 | (i.hi.is_some() as u8) << 1 | if i.pointees.is_empty() { 0 } else { 8 });
            for v in [i.lo, i.hi].into_iter().flatten() {
                s(&mut out, v);
            }
            if !i.pointees.is_empty() {
                u(&mut out, i.pointees.len() as u64);
                for (w, n) in &i.pointees {
                    u(&mut out, id(w));
                    u(&mut out, *n);
                }
            }
            u(&mut out, i.source as u64);
            u(&mut out, i.pointers);
            u(&mut out, 0);
        }
    }
    let mut file = b"CIV3RNG3".to_vec();
    u(&mut file, 1);
    u(&mut file, out.len() as u64);
    file.extend(out);
    file
}

/// The fixture's function f, and the global guard that its state sets.
const F_ENTRY: u64 = 0x401000;
const GUARD: u64 = 0x500100;

/// The names of the fixture's keys, as an overrides.toml gives them: `function` at
/// F_ENTRY, which sets `global` at GUARD.
fn keys_named(function: &str, global: &str) -> civ3_recomp::keys::Keys {
    let text = format!("[globals]\n{global} = {{ address = {GUARD:#x} }}\n[{function}]\naddress = {F_ENTRY:#x}\nlevel = \"native\"\nglobals = {{ {global} = \"int\" }}\n");
    let mut keys = civ3_recomp::keys::Keys::default();
    keys.add(0, "test.toml", &civ3_recomp::overrides::parse_table(&text).unwrap()).unwrap();
    keys
}

fn record(bases: Vec<B>, inputs: Vec<I>) -> &'static Record {
    Box::leak(Box::new(Record::parse(&bytes(bases, inputs), &keys_named("f", "guard"))))
}

// The file keys a function and a global by address: renamed in overrides.toml,
// they keep their values under the new names.
#[test]
fn a_rename_keeps_the_values() {
    let guard = I { name: "g:guard", n: 2, scalars: 2, lo: Some(-3), hi: Some(5), ..I::default() };
    let data = bytes(Vec::new(), vec![guard]);
    let raw = RawRecord::parse(&data, &keys_named("city_grow", "growth_cap"));
    assert!(raw.function("f").is_none());
    let input = raw.function("city_grow").and_then(|f| raw.input(f, "g:growth_cap")).expect("the renamed global's values");
    assert_eq!((input.n, input.scalars, input.lo, input.hi), (2, 2, Some(-3), Some(5)));
}

/// What the check finds of `st` for a function of one pointer argument in ecx.
fn check_ecx(st: &mut State, rec: &'static Record, kind: &'static str, value: i64, used: &[(i64, i64)]) -> Vec<(String, String)> {
    let args = [(ArgWhere::Reg("ecx"), Kind::new(kind, "pointer"))];
    let plan = Plan::new(rec, "f", &[Some("ecx".to_owned())], &[4], &args);
    check(st, &plan, &[Val::Int(value)], 0, false, used, &mut Memory::default());
    st.ranges.iter().map(|(i, w, _)| (i.clone(), w.clone())).collect()
}

fn check_none(st: &mut State, rec: &'static Record, used: &[(i64, i64)], mem: &mut Memory) -> Vec<(String, String, bool)> {
    let plan = Plan::new(rec, "f", &[], &[], &[]);
    mem.clear();
    check(st, &plan, &[], 0, false, used, mem);
    st.ranges.clone()
}

fn labels(found: &[(String, String)]) -> HashSet<&str> {
    found.iter().map(|(i, _)| i.as_str()).collect()
}

#[test]
fn legacy_pointees_cannot_type_an_object_but_keep_numeric_checks() {
    for source in [0, 1] {
        let rec = record(
            vec![root("units", 0x500000, 4, vec![number("value", 0)]), root("settings", 0x500080, 4, vec![int("amount", 0, -9, 9)])],
            vec![I { name: "ecx", n: 1, pointers: 1, pointees: vec![("units+0x0", 1)], source, ..I::default() }],
        );
        let mut st = State::default();
        let item = DATA + 0x200;
        st.write32(item, 99);
        st.write32(game_place(0x500080), 99);
        let found = check_ecx(&mut st, rec, "fighter", item, &[(item, item + 4)]);
        let names = labels(&found);
        assert!(names.contains("settings|amount"), "historical numeric bounds still apply: {found:?}");
        assert_eq!(names.contains("ecx->units|value"), source != 0, "only a lifetime-checked source establishes the layout: {found:?}");
    }
}

/// `field_finding` of one field, written by itself.
fn finding(data: &[(i64, Vec<u8>)], at: i64, f: &Field, limit: Option<&'static Limit>, scenario: Option<(i64, i64)>) -> Option<String> {
    let mut st = State::default();
    for (a, d) in data {
        st.write(*a, d);
    }
    let mut mem = Memory::default();
    mem.sync(&st);
    let (mut own, mut runs) = (Segments::default(), Runs::default());
    mem.own_writes(0, &mut own, &mut runs);
    let rule = make_rule(f, 0, "x", limit, scenario);
    field_finding(&st, &own, at, &rule, f)
}

fn plain_field(kind: u8, size: i64, n: u64, addresses: Option<u64>, nulls: Option<u64>, lo: i64, hi: i64) -> Field {
    Field {
        name: 0,
        kind,
        number: false,
        size,
        offset: 0,
        n,
        dims: (0, 0),
        addresses,
        nulls,
        nans: None,
        lo: Some(Num::Int(lo)),
        hi: Some(Num::Int(hi)),
        values: Values::Absent,
    }
}

fn limit(lo: Option<i64>, hi: Option<i64>, even: bool, mask: Option<i64>, values: Option<Vec<i64>>) -> &'static Limit {
    Box::leak(Box::new(Limit { lo, hi, even, mask, values, why: "a test's".to_owned() }))
}

// `fields_of`'s sweep over the sorted fields and runs skips what it can and takes passing
// values on the fast path; a loop of every field without either is the reference. A field
// of size 8 is a double: `make_rule` refuses an integer of 8 bytes, which ranges.bin has none of.
#[test]
fn field_scan_matches_a_plain_loop() {
    let mut rng = Random::from_int(11);
    let field = |name, offset, size, kind, count| F {
        name,
        kind,
        size,
        offset,
        n: 5,
        dims: vec![(size, count)],
        addresses: Some(1),
        nulls: Some(1),
        lo: Some(-10),
        hi: Some(30),
    };
    let fields = vec![
        field("byte", 0, 1, b'i', 8),
        field("word", 8, 2, b'u', 8),
        field("int", 24, 4, b'i', 8),
        field("ptr", 56, 4, b'p', 8),
        field("float", 88, 4, b'f', 8),
        field("wide", 120, 8, b'f', 4),
    ];
    let rec = record(vec![root("root", 0x500000, 160, fields)], Vec::new());
    let base = game_place(0x500000);
    let mut mem = Memory::default();
    let tables = rec.tables();
    let id = rec.raw.base_id("root").unwrap();
    let mut found_any = false;
    for k in 0..100 {
        let mut st = State::default();
        for _ in 0..20 {
            let (off, n) = (rng.randrange_to(160), rng.randrange(1, 12) as usize);
            let data = rng.randbytes(n);
            st.write(base + off, &data);
        }
        if k % 3 != 0 {
            st.typed_parts.push((("root".to_owned(), base), vec![(base + 4, base + 40), (base + 60, base + 148)]));
        }
        if k % 2 != 0 {
            st.reached.push((Where::Address(base), 12, "a marked byte"));
        }
        let used = [(base, base + rng.randrange(80, 161))];
        let actual: Vec<(String, String)> = check_none(&mut st, rec, &used, &mut mem).into_iter().map(|(i, w, _)| (i, w)).collect();

        let mut plain = Memory::default();
        plain.sync(&st);
        let (mut own, mut runs) = (Segments::default(), Runs::default());
        plain.own_writes(0, &mut own, &mut runs);
        let spans: Option<&Vec<(i64, i64)>> = st.typed_parts.first().map(|p| &p.1);
        let stop = if spans.is_some() { base + 160 } else { used[0].1 };
        let flat = &tables.flat[id];
        let mut expected: Vec<(String, String)> = Vec::new();
        for (off, slot) in flat.offs.iter().zip(&flat.slots) {
            let rule = &tables.rules[*slot as usize];
            let addr = base + off;
            let n = rule.size as i64;
            if addr >= stop || expected.iter().any(|(l, _)| *l == rule.label) {
                continue;
            }
            if spans.is_some_and(|s| !s.iter().any(|(lo, hi)| *lo <= addr && addr + n <= *hi)) {
                continue;
            }
            let f = &rec.raw.fields[rule.field as usize];
            if let Some(why) = field_finding(&st, &own, addr, rule, f) {
                if !marked_at(&st, addr, n) {
                    expected.push((rule.label.clone(), why));
                }
            }
        }
        assert_eq!(actual, expected, "state {k}");
        found_any |= !expected.is_empty();
    }
    assert!(found_any, "the states have values outside the record");
}

// A Limit's bounds are integers: limits.toml has no others (`limits` refuses them).
#[test]
fn field_passes_match_the_full_check() {
    const VALUES: [i64; 21] = [
        0, 1, 2, 3, 4, -1, -10, -11, 30, 31, 40, 50, 51, 0x7FFFFFFF, 0x80000000, 0x20000000, 0x20000001, 0x21000100, 0x23000000, 0x2F000000, 0xFFFFFFFF,
    ];
    let limits: Vec<Option<&'static Limit>> = vec![
        None,
        Some(limit(Some(-20), Some(40), false, None, None)),
        Some(limit(None, None, false, Some(15), None)),
        Some(limit(None, None, false, None, Some(vec![4, 40]))),
        Some(limit(Some(-20), Some(40), true, None, None)),
    ];
    for size in [1i64, 2, 4] {
        let kinds: &[u8] = if size == 4 { b"iup" } else { b"iu" };
        for kind in kinds {
            for (n, addresses, nulls) in [(5, 0, 0), (5, 0, 5), (5, 2, 1), (0, 1, 0)] {
                let f = plain_field(*kind, size, n, Some(addresses), Some(nulls), -10, 30);
                for lim in &limits {
                    for scenario in [None, Some((40, 50))] {
                        let rule = make_rule(&f, 0, "x", *lim, scenario);
                        for value in VALUES {
                            let data = (value & ((1 << (8 * size)) - 1)).to_le_bytes()[..size as usize].to_vec();
                            for (at, written) in [(0x1000, data.clone()), (0xFFF, data.clone()), (0x1000, data[..data.len() - 1].to_vec())] {
                                let mut st = State::default();
                                st.write(at, &written);
                                let mut mem = Memory::default();
                                mem.sync(&st);
                                let (mut own, mut runs) = (Segments::default(), Runs::default());
                                mem.own_writes(0, &mut own, &mut runs);
                                if rule.passes(own.word(&st, at, size as usize)) {
                                    assert_eq!(field_finding(&st, &own, at, &rule, &f), None, "{} {size} {value:#x} {at:#x} {written:?}", *kind as char);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

#[test]
fn repeated_field_findings_stay_with_their_state() {
    let rec = record(
        vec![
            root("root", 0x500000, 8, Vec::new()),
            B { name: "root[]", parent: "root", kind: b'e', size: 4, dims: vec![(4, 2)], fields: vec![int("value", 0, 1, 1)], ..B::default() },
        ],
        Vec::new(),
    );
    let at = game_place(0x500000);
    let mut mem = Memory::default();
    for (first, marked, expected) in [(5, false, 5), (7, false, 7), (9, true, 10)] {
        let mut st = State::default();
        st.write(at, &pack("<ii", &[first, first + 1]));
        if marked {
            st.reached.push((Where::Address(at), 4, "first element's edge case"));
        }
        let found = check_none(&mut st, rec, &[], &mut mem);
        assert_eq!(found, [("root[]|value".to_owned(), format!("{expected}, outside 1..1"), false)]);
    }
}

#[test]
fn placement_ends() {
    let mut rng = Random::from_int(1);
    let random: Vec<(i64, i64)> = (0..200).map(|_| (rng.randrange_to(100), rng.randrange_to(100))).collect();
    let rec = record(Vec::new(), Vec::new());
    let st = State::default();
    for spans in [Vec::new(), vec![(2, 10), (4, 7), (6, 12), (12, 15), (4, 7)], random] {
        let mut s = Scratch::default();
        let mut c = Check { st: &st, rec: &rec.raw, t: rec.tables(), used: &spans, s: &mut s };
        for at in -1..102 {
            let expected = spans.iter().filter(|(lo, hi)| *lo <= at && at < *hi).map(|(_, hi)| *hi).min().unwrap_or(M32 + 1);
            assert_eq!(c.end(at), expected, "{spans:?} {at}");
        }
    }
}

#[test]
fn pointer_boundaries() {
    for (lo, hi) in TESTER {
        for v in [lo - 1, lo, lo + 1, hi - 1, hi, hi + 1, 0, -1, 0xFFFFFFFF] {
            assert_eq!(tester_pointer(v), TESTER.iter().any(|(a, b)| *a <= v && v < *b), "{v:#x}");
        }
    }
}

// A field the walk declares a number (U) keeps its values that are addresses as values:
// the tester's value that is its own address is checked against them, as another number.
#[test]
fn declared_numbers_have_no_addresses() {
    let fourcc = F { name: "fourcc", kind: b'U', size: 4, offset: 8, n: 1, addresses: Some(0), lo: Some(DATA + 0x10), hi: Some(DATA + 0x10), ..F::default() };
    let rec = record(vec![root("io", 0x500000, 0x10, vec![fourcc])], vec![]);
    let raw = &rec.raw;
    let f = raw.field_of(&raw.bases[raw.base_id("io").unwrap()], "fourcc").unwrap();
    assert_eq!((f.kind, f.number), (b'u', true));
    let at = |v: i64| finding(&[(DATA, pack("<I", &[v]))], DATA, f, None, None);
    assert_eq!(at(DATA + 0x10), None);
    let why = at(DATA + 0x14).expect("an address the games never had");
    assert!(why.starts_with("an address, never in the games"), "{why}");
}

// One session's record of the game's turns and an input of function f.
fn session(lo: i64, hi: i64, nulls: u64) -> &'static Record {
    let turn = F { name: "turn[]", kind: b'i', size: 4, offset: 8, n: 2, dims: vec![(4, 2)], addresses: Some(0), nulls: None, lo: Some(lo), hi: Some(hi) };
    let ecx = I { name: "ecx", n: 3, nulls, pointers: 1, scalars: nulls, ..I::default() };
    record(vec![root("game", 0x500000, 0x20, vec![turn])], vec![ecx])
}

#[test]
fn check_finds_what_no_game_has() {
    let rec = session(1, 5, 0);
    let game = game_place(0x500000);
    let mut st = State::default();
    st.write(game + 8, &pack("<ii", &[3, 9]));
    let found = check_ecx(&mut st, rec, "pointer:4", 0, &[]);
    assert_eq!(labels(&found), HashSet::from(["ecx pointer:4", "game|turn[]"]));
    // A value a mark of reached.toml passes passes.
    st.reached.push((Where::Address(game + 12), 4, "the game's own"));
    st.reached.push((Where::Name("ecx".to_owned()), 4, "the game's own"));
    assert_eq!(check_ecx(&mut st, rec, "pointer:4", 0, &[]), []);
}

#[test]
fn a_byte_global_is_checked_at_its_size() {
    // A one-byte global's 0x80, which the recorder holds as -128 (value_hash.cpp's
    // InputStat::add of a probe of size 1), is inside its record; 0x81 is not.
    let guard = I { name: "g:guard", n: 1, scalars: 1, lo: Some(-128), hi: Some(-128), ..I::default() };
    let rec = record(Vec::new(), vec![guard]);
    let found = |value: i64, size: u32| {
        let args = [(ArgWhere::Global(0), Kind::new("only-of", "only-of"))];
        let plan = Plan::new(rec, "f", &[Some("g:guard".to_owned())], &[size], &args);
        let mut st = State::default();
        check(&mut st, &plan, &[Val::Int(value)], 0, false, &[], &mut Memory::default());
        st.ranges.len()
    };
    assert_eq!(found(0x80, 1), 0);
    assert_eq!(found(0x81, 1), 1);
    // Read as a dword, it would be 128, outside.
    assert_eq!(found(0x80, 4), 1);
    assert_eq!(input_sizes(1, &["guard", "table+4", "wide"], 1, 0, |n| (n == "guard").then_some(1).or((n == "wide").then_some(0x10))), [4, 1, 4, 4, 4]);
    assert!(recorded_outside(Some(rec), "f", Some("g:guard"), 1, &[0x80]).is_empty());
    // The record has no list of values here: its least and greatest.
    assert_eq!(recorded_outside(Some(rec), "f", Some("g:guard"), 4, &[0x80]), [-128, -128]);
}

#[test]
fn limits_of_a_field() {
    // A value outside the record passes inside the game's limit, and an odd map width
    // fails where the game makes them even.
    let f = plain_field(b'i', 4, 1, None, None, 60, 60);
    let data = vec![(0x1000, pack("<iii", &[20, 21, 10]))];
    let setup = limit(Some(16), Some(362), true, None, None);
    assert_eq!(finding(&data, 0x1000, &f, Some(setup), None), None);
    assert!(finding(&data, 0x1004, &f, Some(setup), None).is_some());
    assert!(finding(&data, 0x1008, &f, Some(setup), None).is_some());
    // Or inside the scenario files' values of it.
    assert_eq!(finding(&data, 0x1008, &f, None, Some((5, 20))), None);
    assert!(finding(&data, 0x1004, &f, None, Some((5, 20))).is_some());
    // A pointer field holding a number fails.
    let p = plain_field(b'p', 4, 2, None, Some(1), 0, 0);
    assert!(finding(&data, 0x1000, &p, None, None).is_some());
    let data = vec![(0x1000, pack("<I", &[DATA + 0x100]))];
    assert_eq!(finding(&data, 0x1000, &p, None, None), None);
}

/// A base's objects as the walk finds them, for `st`, whose placements are `used`.
fn objects(rec: &'static Record, st: &State, used: &[(i64, i64)], key: &str) -> Vec<i64> {
    let mut mem = Memory::default();
    mem.sync(st);
    let mut s = Scratch::default();
    mem.own_writes(0, &mut s.own, &mut s.runs);
    prepare(st, &rec.raw, &mut s);
    let mut c = Check { st, rec: &rec.raw, t: rec.tables(), used, s: &mut s };
    let id = rec.raw.base_id(key).unwrap();
    c.walk(id);
    c.range_of(id).map(|k| c.s.found[k]).collect()
}

#[test]
fn embedded_walk_keeps_neighbouring_objects_apart() {
    let list = game_place(0x500000);
    let (slots, city, entries) = (DATA + 0x100, DATA + 0x200, DATA + 0x400);
    let rec = record(
        vec![
            root("city_list", 0x500000, 0x18, Vec::new()),
            B { name: "cities[]", parent: "city_list", kind: b'h', size: 0x80, ..B::default() },
            B { name: "cities[].queue", parent: "cities[]", kind: b'e', offset: 0x20, size: 0x10, fields: vec![pointer("entries", 0)], ..B::default() },
            B { name: "cities[].queue.entries[]", parent: "cities[].queue", kind: b'h', size: 4, ..B::default() },
        ],
        Vec::new(),
    );
    for disjoint in [false, true] {
        for extent in [0x10, 0x24, 0x80] {
            // A short city's neighbour has pointer-shaped bytes at the place a full city's
            // queue would occupy. Moving those bytes into the city's own allocation makes
            // the queue real, even when only its pointer prefix is placed, and its entries
            // must be followed.
            let mut st = State::default();
            st.write(list + 4, &pack("<I", &[slots]));
            st.write(list + 0x10, &[0; 4]);
            st.write(slots, &pack("<iI", &[-1, city + 0x1C]));
            st.write(city + 4, &[0; 4]);
            st.write(city + 0x20, &[pack("<I", &[entries]), vec![0; 12]].concat());
            st.write(entries, &[0; 4]);
            let present = extent >= 0x24;
            let stop = city + extent;
            let used = if disjoint { Vec::new() } else { vec![(city, stop)] };
            if disjoint {
                st.parts.push(vec![city + 4, city + 8, city]);
                if present {
                    st.parts.push(vec![city + 0x20, city + extent.min(0x30), city]);
                }
            }
            let want = |v: i64| if present { vec![v] } else { Vec::new() };
            assert_eq!(objects(rec, &st, &used, "cities[].queue"), want(city + 0x20), "{disjoint} {extent:#x}");
            assert_eq!(objects(rec, &st, &used, "cities[].queue.entries[]"), want(entries), "{disjoint} {extent:#x}");
        }
    }
}

#[test]
fn embedded_array_keeps_every_element() {
    let at = game_place(0x500000);
    let rec = record(
        vec![
            root("players", 0x500000, 0x20, Vec::new()),
            B { name: "players[]", parent: "players", kind: b'e', size: 0x10, dims: vec![(0x10, 2)], ..B::default() },
        ],
        Vec::new(),
    );
    let mut st = State::default();
    st.write(at, &[0; 0x20]);
    assert_eq!(objects(rec, &st, &[(at, at + 0x20)], "players[]"), [at, at + 0x10]);
}

#[test]
fn array_walk_stops_before_neighbour_allocation() {
    let (at, slots) = (game_place(0x500000), DATA + 0x100);
    let rec = record(
        vec![
            root("city_list", 0x500000, 0x18, vec![pointer("slots", 4)]),
            B { name: "city_list.slots[]", parent: "city_list", kind: b'h', size: 8, ..B::default() },
        ],
        Vec::new(),
    );
    let mut st = State::default();
    st.write(at + 4, &pack("<I", &[slots]));
    st.write(slots, &[0; 8]);
    st.write(slots + 8, &[0; 8]);
    for count in [1, 2] {
        let want: Vec<i64> = (0..count).map(|i| slots + 8 * i).collect();
        assert_eq!(objects(rec, &st, &[(slots, slots + 8 * count)], "city_list.slots[]"), want);
    }
}

// The real record: the two flags whose setters store 1 for borrowed storage rather than
// its address are numbers, so an odd value is outside the sample, never a pointer's error.
#[test]
fn borrowed_flags_are_recorded_as_integers() {
    let rec = super::record().expect("the record is in the repository");
    // Every field of it is of a type and size `make_rule` takes.
    rec.tables();
    let raw = &rec.raw;
    for (base, field) in [("scenario.terrains[]", "resource_bits_borrowed"), ("scenario.governments[]", "relations_borrowed")] {
        let f = raw.field_of(&raw.bases[raw.base_id(base).unwrap()], field).unwrap();
        assert_eq!(f.kind, b'u', "{base}");
        let data = vec![(DATA, pack("<I", &[1]))];
        if let Some(why) = finding(&data, DATA, f, None, None) {
            assert!(why.contains("outside"), "{why}");
        }
    }
}

#[test]
fn partial_record_does_not_claim_another_pointer() {
    let (place, item) = (game_place(0x500000), DATA + 0x200);
    let rec = record(
        vec![
            root("scenario", 0x500000, 8, vec![pointer("terrains", 4)]),
            B { name: "scenario.terrains[]", parent: "scenario", kind: b'h', size: 12, fields: vec![number("value", 8)], ..B::default() },
        ],
        vec![I { name: "ecx", n: 1, pointers: 1, pointees: vec![("scenario+0x0", 1)], source: 1, ..I::default() }],
    );
    for anchored in [false, true] {
        let mut st = State::default();
        st.write(place + 4, &pack("<I", &[item]));
        st.write(item + 8, &pack("<I", &[9]));
        st.parts.push(vec![item + 8, item + 12, item]);
        if anchored {
            st.write(item, &[0; 4]);
            st.parts.push(vec![item, item + 4, item]);
        }
        let found = check_ecx(&mut st, rec, "fighter", item, &[]);
        // Its late fields still get checked, but only owning its base makes it evidence of
        // an argument's pointer kind.
        let names = labels(&found);
        assert!(names.contains("scenario.terrains[]|value"), "{found:?}");
        assert_eq!(names.contains("ecx fighter"), anchored, "{found:?}");
    }
}

#[test]
fn partial_records_with_same_base_keep_their_own_fields() {
    let (place, item, table) = (game_place(0x500000), DATA + 0x200, DATA + 0x800);
    let rec = record(
        vec![
            root("scenario", 0x500000, 8, vec![pointer("jobs", 0), pointer("peers", 4)]),
            B { name: "scenario.jobs[]", parent: "scenario", kind: b'h', size: 12, fields: vec![number("unread", 0), number("value", 8)], ..B::default() },
            B { name: "scenario.peers[]", parent: "scenario", kind: b'h', size: 12, fields: vec![pointer("vtable", 0), number("neighbour", 8)], ..B::default() },
        ],
        vec![I { name: "ecx", n: 1, pointers: 1, pointees: vec![("scenario+0x0", 1)], source: 1, ..I::default() }],
    );
    let mut st = State::default();
    st.write(place, &pack("<II", &[item, item]));
    st.write(item, &pack("<I", &[table]));
    st.write(item + 8, &pack("<I", &[9]));
    st.parts = vec![vec![item, item + 4, item], vec![item + 8, item + 12, item]];
    st.typed_parts = vec![
        (("scenario.jobs[]".to_owned(), item), vec![(item + 8, item + 12)]),
        (("scenario.peers[]".to_owned(), item), vec![(item, item + 4)]),
    ];
    let judge = |found: &[(String, String)]| {
        let names = labels(found);
        assert!(names.contains("scenario.jobs[]|value"), "{found:?}");
        assert!(!names.contains("scenario.jobs[]|unread"), "{found:?}");
        assert!(!names.contains("scenario.peers[]|neighbour"), "{found:?}");
        let why = &found.iter().find(|(i, _)| i == "ecx fighter").unwrap_or_else(|| panic!("{found:?}")).1;
        assert!(why.contains("pointer to scenario.peers[]"), "{why}");
    };
    judge(&check_ecx(&mut st, rec, "fighter", item, &[]));
    // A normal short allocation sharing that nominal base also ends with its own bytes,
    // before the partial record's late field.
    st.typed_parts.remove(1);
    st.parts = vec![vec![item + 8, item + 12, item]];
    judge(&check_ecx(&mut st, rec, "fighter", item, &[(item, item + 4), (item + 8, item + 12)]));
}

// Every limit is of a field that the record has, or of an input it records: a global's of
// some function, an argument's of its function.
#[test]
fn limits_name_recorded_fields() {
    let raw = &super::record().expect("the record is in the repository").raw;
    let mut invalid = Vec::new();
    for key in super::limits().keys() {
        if key.starts_with("kind:") || key.starts_with("input:") {
            continue;
        }
        let valid = if key.starts_with("g:") {
            raw.functions.iter().any(|f| raw.input(f, key).is_some())
        } else if let Some((base, field)) = key.split_once('|') {
            raw.base_id(base).is_some_and(|b| raw.field_of(&raw.bases[b], field).is_some())
        } else {
            let (function, input) = key.split_once(':').unwrap_or((key, ""));
            // A session may record the function without ever capturing this
            // input. The entry, as for an entirely unrecorded function, names it.
            raw.function(function).is_some_and(|f| raw.input(f, input).is_some())
                || override_inputs(function).is_some_and(|names| names.iter().any(|n| n == input))
        };
        if !valid {
            invalid.push(key.as_str());
        }
    }
    invalid.sort_unstable();
    assert!(invalid.is_empty(), "limits with no recorded field or declared input:\n{}", invalid.join("\n"));
}

/// The inputs of overrides.toml's entry of `function` (its args and globals)
/// as the record names them (`inputs`), or None without an entry with args.
fn override_inputs(function: &str) -> Option<Vec<String>> {
    static OVERRIDES: std::sync::OnceLock<civ3_gen::toml::Table> = std::sync::OnceLock::new();
    let table = OVERRIDES.get_or_init(|| {
        let path = format!("{REPO}/civ3/overrides.toml");
        civ3_gen::toml::parse(&std::fs::read_to_string(&path).unwrap_or_else(|e| panic!("{path}: {e}")))
    });
    let entry = table.get(function)?.as_table()?;
    let args: Vec<&str> = entry.get("args")?.as_array()?.iter().filter_map(|a| a.as_str()).collect();
    let globals: Vec<&str> = entry
        .get("globals")
        .and_then(|g| g.as_table())
        .map_or_else(Vec::new, |g| g.items.iter().map(|(k, _)| k.as_str()).collect());
    Some(super::inputs(&args, &globals, 0, 0).into_iter().flatten().collect())
}
