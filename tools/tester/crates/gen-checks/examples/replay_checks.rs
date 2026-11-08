//! Replays a capture of Python's settle, check and ranges.check calls (a scratch
//! script writes it, never committed: it holds game-derived bytes) and compares
//! every outcome: replay_checks <capture dir>, which has capture.bin and the
//! record variants rec<k>.bin; real_biq reads the install in CIV3_DIR.

use std::collections::{BTreeMap, HashMap};
use std::fs::File;
use std::io::{BufReader, Read};
use std::time::Instant;

use civ3_gen::args::{Kind, Val, Where as ArgWhere};
use civ3_gen::state::{Sparse, State, Where};
use civ3_gen_checks::invariants::{self, Places};
use civ3_gen_checks::memory::Memory;
use civ3_gen_checks::ranges::{self, Plan, Record};
use civ3_gen_checks::real_biq;

struct R(BufReader<File>);

impl R {
    fn byte(&mut self) -> Option<u8> {
        let mut b = [0];
        self.0.read_exact(&mut b).ok()?;
        Some(b[0])
    }
    fn b(&mut self) -> u8 {
        self.byte().expect("a byte")
    }
    fn u32(&mut self) -> u32 {
        let mut b = [0; 4];
        self.0.read_exact(&mut b).expect("four bytes");
        u32::from_le_bytes(b)
    }
    fn i64(&mut self) -> i64 {
        let mut b = [0; 8];
        self.0.read_exact(&mut b).expect("eight bytes");
        i64::from_le_bytes(b)
    }
    fn bytes(&mut self) -> Vec<u8> {
        let n = self.u32() as usize;
        let mut v = vec![0; n];
        self.0.read_exact(&mut v).expect("the bytes");
        v
    }
    fn str(&mut self) -> String {
        String::from_utf8(self.bytes()).expect("UTF-8")
    }
    fn writes(&mut self) -> Vec<(u32, Vec<u8>)> {
        (0..self.u32())
            .map(|_| {
                let a = self.u32();
                let n = self.u32() as usize;
                let mut v = vec![0; n];
                self.0.read_exact(&mut v).expect("a write");
                (a, v)
            })
            .collect()
    }
}

fn leak(s: String) -> &'static str {
    Box::leak(s.into_boxed_str())
}

// A finding's or an invariant's kind: its text without its numbers.
fn shape(text: &str) -> String {
    let b = text.as_bytes();
    let mut out = String::new();
    let mut k = 0;
    while k < b.len() {
        let start = k;
        if b[k] == b'-' && b.get(k + 1).is_some_and(u8::is_ascii_digit) {
            k += 1;
        }
        if b.get(k).is_some_and(u8::is_ascii_digit) {
            if b[k] == b'0' && b.get(k + 1) == Some(&b'x') {
                k += 2;
                while b.get(k).is_some_and(u8::is_ascii_hexdigit) {
                    k += 1;
                }
            } else {
                while b.get(k).is_some_and(|c| c.is_ascii_digit() || *c == b'.' && b.get(k + 1).is_some_and(u8::is_ascii_digit)) {
                    k += 1;
                }
            }
            out.push('#');
        } else {
            k = start + 1;
            out.push(b[start] as char);
        }
    }
    out
}

fn main() {
    let dir = std::env::args().nth(1).expect("the capture's folder");
    let game = std::env::var("CIV3_DIR").expect("CIV3_DIR");
    real_biq::load(&game);
    let mut recs: Vec<&'static Record> = Vec::new();
    while let Ok(data) = std::fs::read(format!("{dir}/rec{}.bin", recs.len())) {
        let t = Instant::now();
        let rec: &'static Record = Box::leak(Box::new(Record::parse(&data)));
        let parsed = t.elapsed();
        let t = Instant::now();
        rec.scenario_limit("");
        println!("record {}: parsed in {parsed:?}, its tables in {:?}", recs.len(), t.elapsed());
        recs.push(rec);
    }
    let mut plans: HashMap<(usize, String), Plan> = HashMap::new();
    let mut r = R(BufReader::with_capacity(1 << 20, File::open(format!("{dir}/capture.bin")).expect("capture.bin")));
    let (mut records, mut with_ranges, mut invalids, mut findings, mut settles, mut added) = (0u64, 0u64, 0u64, 0u64, 0u64, 0u64);
    let mut bad = 0u64;
    let (mut with_parts, mut with_typed, mut with_objects, mut with_reached) = (0u64, 0u64, 0u64, 0u64);
    let mut invariant_counts: BTreeMap<String, u64> = BTreeMap::new();
    let mut finding_kinds: BTreeMap<String, u64> = BTreeMap::new();
    // Real states' times, on states that went through all three.
    let (mut ours, mut python) = ([0u128; 3], [0u128; 3]);
    let (mut timed, mut writes_total) = (0u64, 0u64);
    let mut mem = Memory::default();
    let mut st = State::default();
    let mut vals: Vec<Val> = Vec::new();
    let mut scratch: Vec<(u32, Vec<u8>)>;
    let mut name_cache: HashMap<String, &'static str> = HashMap::new();
    loop {
        let Some(tag) = r.byte() else { break };
        if tag == b'T' {
            bad += tables(&r.str(), recs[0]);
            continue;
        }
        assert_eq!(tag, b'R');
        records += 1;
        let name = r.str();
        let mut places = HashMap::new();
        for _ in 0..r.u32() {
            let k = r.str();
            places.insert(k, r.i64());
        }
        let places = Places::new(&places);
        let used: Vec<(i64, i64)> = (0..r.u32()).map(|_| (r.i64(), r.i64())).collect();
        let own = r.u32() as usize;
        let edge = r.b() != 0;
        let settled = r.b() != 0;
        let inputs: Vec<Option<String>> =
            (0..r.u32()).map(|_| if r.b() != 0 { Some(r.str()) } else { None }).collect();
        let args: Vec<(ArgWhere, Kind)> = (0..r.u32())
            .map(|_| {
                let text = r.str();
                let base = r.str();
                let text: &'static str = name_cache.entry(text.clone()).or_insert_with(|| leak(text));
                let base: &'static str = name_cache.entry(base.clone()).or_insert_with(|| leak(base));
                let where_ = match r.b() {
                    0 => ArgWhere::Stack,
                    1 => ArgWhere::Reg(leak(r.str())),
                    2 => ArgWhere::Global(r.i64()),
                    _ => ArgWhere::Thread(r.i64()),
                };
                (where_, Kind::new(text, base))
            })
            .collect();
        vals.clear();
        for _ in 0..r.u32() {
            vals.push(match r.b() {
                1 => Val::Int(r.i64()),
                2 => Val::Words((0..r.u32()).map(|_| r.i64()).collect()),
                3 => {
                    let data = r.bytes();
                    let set = r.bytes();
                    Val::Bytes(Sparse { data, set })
                }
                _ => Val::None,
            });
        }
        st.reset();
        for _ in 0..r.u32() {
            let kind = r.str();
            let kind: &'static str = name_cache.entry(kind.clone()).or_insert_with(|| leak(kind));
            st.objects.push((kind, r.i64()));
        }
        for _ in 0..r.u32() {
            let part = (0..r.u32()).map(|_| r.i64()).collect();
            st.parts.push(part);
        }
        for _ in 0..r.u32() {
            let key = (r.str(), r.i64());
            let spans = (0..r.u32()).map(|_| (r.i64(), r.i64())).collect();
            st.typed_parts.push((key, spans));
        }
        let mut reached = Vec::new();
        for _ in 0..r.u32() {
            let where_ = if r.b() != 0 { Where::Name(r.str()) } else { Where::Address(r.i64()) };
            let size = r.i64();
            reached.push((where_, size, r.str()));
        }
        scratch = r.writes();
        for (a, d) in &scratch {
            st.write(*a as i64, d);
        }
        writes_total += scratch.len() as u64;
        let before = st.write_count();
        let py_added = r.writes();
        let invalid = r.str();
        let has_ranges = r.b() != 0;
        let outcomes: Vec<Vec<(String, String, bool)>> = if has_ranges {
            (0..r.u32())
                .map(|_| (0..r.u32()).map(|_| (r.str(), r.str(), r.b() != 0)).collect())
                .collect()
        } else {
            Vec::new()
        };
        let py_ns = [r.i64(), r.i64(), r.i64()];

        let t0 = Instant::now();
        if settled {
            invariants::settle(&mut st, &places, &mut mem);
            settles += 1;
        } else {
            mem.clear();
        }
        let t1 = Instant::now();
        let ours_added: Vec<(u32, &[u8])> = (before..st.write_count()).map(|k| st.write_at(k)).collect();
        let same = ours_added.len() == py_added.len()
            && ours_added.iter().zip(&py_added).all(|(a, b)| a.0 == b.0 && a.1 == &b.1[..]);
        added += py_added.len() as u64;
        if !same {
            bad += 1;
            println!("settle differs: record {records} {name}: ours {ours_added:x?}, Python's {py_added:x?}");
        }
        let t2 = Instant::now();
        let got = match invariants::check(&st, &places, &used, &mut mem) {
            Ok(()) => String::new(),
            Err(civ3_gen::harness::GenError::Invalid(e)) => e,
            Err(e) => panic!("{e:?}"),
        };
        let t3 = Instant::now();
        if got != invalid {
            bad += 1;
            println!("check differs: record {records} {name}: ours {got:?}, Python's {invalid:?}");
        }
        if !invalid.is_empty() {
            invalids += 1;
            let what = invalid.split(':').next().unwrap_or("");
            *invariant_counts.entry(format!("{what}: {}", shape(&invalid[what.len() + 1..]))).or_default() += 1;
        }
        with_parts += !st.parts.is_empty() as u64;
        with_typed += !st.typed_parts.is_empty() as u64;
        with_objects += !st.objects.is_empty() as u64;
        with_reached += !reached.is_empty() as u64;
        st.reached = reached;
        if has_ranges {
            with_ranges += 1;
            for (k, want) in outcomes.iter().enumerate() {
                let plan = plans
                    .entry((k, name.clone()))
                    .or_insert_with(|| Plan::new(recs[k], &name, &inputs, &args));
                let t4 = Instant::now();
                ranges::check(&mut st, plan, &vals, own, edge, &used, &mut mem);
                let t5 = Instant::now();
                if k == 0 && settled && invalid.is_empty() {
                    timed += 1;
                    ours[0] += (t1 - t0).as_nanos();
                    ours[1] += (t3 - t2).as_nanos();
                    ours[2] += (t5 - t4).as_nanos();
                    for j in 0..3 {
                        python[j] += py_ns[j] as u128;
                    }
                }
                findings += want.len() as u64;
                if st.ranges != *want {
                    bad += 1;
                    println!("ranges differ: record {records} {name} variant {k}:");
                    let first = st.ranges.iter().zip(want).position(|(a, b)| a != b);
                    println!("  counts ours {} Python's {}; first difference {first:?}", st.ranges.len(), want.len());
                    if let Some(at) = first {
                        println!("  ours    {:?}\n  Python's {:?}", st.ranges[at], want[at]);
                    } else if st.ranges.len() > want.len() {
                        println!("  ours has {:?}", st.ranges[want.len()]);
                    } else {
                        println!("  Python's has {:?}", want[st.ranges.len()]);
                    }
                }
                for (_, why, _) in want {
                    *finding_kinds.entry(shape(why)).or_default() += 1;
                }
            }
        }
        if bad > 20 {
            println!("too many differences");
            break;
        }
    }
    println!(
        "records {records} (settled {settles}, with ranges {with_ranges}): {bad} differ; settle writes {added}, InvalidStates {invalids}, findings {findings}"
    );
    println!("with parts {with_parts}, typed parts {with_typed}, objects {with_objects}, reached marks {with_reached}");
    println!("timed {timed} real states, {writes_total} writes in all records");
    for (j, what) in ["settle", "check", "ranges"].iter().enumerate() {
        println!(
            "{what}: ours {:.2} us/state, Python {:.2} us/state, ratio {:.0}",
            ours[j] as f64 / timed.max(1) as f64 / 1000.0,
            python[j] as f64 / timed.max(1) as f64 / 1000.0,
            python[j] as f64 / ours[j].max(1) as f64
        );
    }
    let (o, p): (u128, u128) = (ours.iter().sum(), python.iter().sum());
    println!(
        "all: ours {:.0} states/s, Python {:.0} states/s",
        timed as f64 / (o as f64 / 1e9),
        timed as f64 / (p as f64 / 1e9)
    );
    println!("--- invariants fired");
    for (k, n) in &invariant_counts {
        println!("{n:7} {k}");
    }
    println!("--- finding kinds");
    let mut kinds: Vec<_> = finding_kinds.into_iter().collect();
    kinds.sort();
    for (k, n) in &kinds {
        println!("{n:9} {k}");
    }
    std::process::exit(if bad == 0 { 0 } else { 1 });
}

fn py_option(v: Option<i64>) -> String {
    v.map_or("None".to_owned(), |x| x.to_string())
}

// The record of the tables: limits, scenario limits, the C runtime's functions,
// inputs, recorded_outside and static_field.
fn tables(text: &str, rec: &'static Record) -> u64 {
    let mut bad = 0;
    let (mut limits, mut scenario, mut crt) = (0, 0, 0);
    let mut inputs_want: HashMap<&str, &str> = HashMap::new();
    let (mut inputs, mut outside, mut statics) = (0, 0, 0);
    for line in text.split('\n') {
        let (kind, rest) = line.split_once(' ').unwrap_or((line, ""));
        let mut differs = |what: &str, ours: String, py: &str| {
            if ours != py {
                bad += 1;
                println!("{what} differs: ours {ours:?}, Python's {py:?}");
            }
        };
        match kind {
            "limit" => {
                limits += 1;
                let key = rest.split(" lo=").next().unwrap();
                let l = ranges::limits().get(key).unwrap_or_else(|| panic!("no limit {key}"));
                let values = l.values.as_ref().map_or("None".to_owned(), |v| {
                    format!("[{}]", v.iter().map(i64::to_string).collect::<Vec<_>>().join(", "))
                });
                let ours = format!(
                    "{key} lo={} hi={} even={} mask={} values={values} why={}",
                    py_option(l.lo),
                    py_option(l.hi),
                    if l.even { "True" } else { "False" },
                    py_option(l.mask),
                    l.why.replace('\n', " ")
                );
                differs("limit", ours, rest);
            }
            "scenario" => {
                scenario += 1;
                let (key, values) = rest.rsplit_once(' ').map(|(a, hi)| {
                    let (key, lo) = a.rsplit_once(' ').unwrap();
                    (key, format!("{lo} {hi}"))
                }).unwrap();
                let (lo, hi) = rec.scenario_limit(key).unwrap_or((i64::MIN, i64::MIN));
                differs(key, format!("{lo} {hi}"), &values);
            }
            "crt" => {
                crt += 1;
                if !ranges::crt_functions().contains(rest) {
                    bad += 1;
                    println!("not a C runtime function here: {rest}");
                }
            }
            "inputs" => {
                let (name, want) = rest.split_once(' ').unwrap_or((rest, ""));
                inputs_want.insert(name, want);
            }
            "inputs-of" => {
                inputs += 1;
                let (name, spec) = rest.split_once(' ').unwrap();
                let mut parts = spec.split('\x01');
                let split = |s: &'_ str| -> Vec<String> {
                    if s.is_empty() { Vec::new() } else { s.split('\t').map(str::to_owned).collect() }
                };
                let args = split(parts.next().unwrap());
                let globals = split(parts.next().unwrap());
                let thread: usize = parts.next().unwrap().parse().unwrap();
                let a: Vec<&str> = args.iter().map(String::as_str).collect();
                let g: Vec<&str> = globals.iter().map(String::as_str).collect();
                let ours = ranges::inputs(&a, &g, thread)
                    .into_iter()
                    .map(|x| x.unwrap_or("None".to_owned()))
                    .collect::<Vec<_>>()
                    .join(" ");
                differs(name, ours, inputs_want[name]);
            }
            "outside" => {
                outside += 1;
                let mut p = rest.split('\t');
                let (name, where_, values, want) =
                    (p.next().unwrap(), p.next().unwrap(), p.next().unwrap(), p.next().unwrap());
                let values: Vec<i64> =
                    if values.is_empty() { Vec::new() } else { values.split(',').map(|v| v.parse().unwrap()).collect() };
                let w = (where_ != "None").then_some(where_);
                let ours = ranges::recorded_outside(Some(rec), name, w, &values)
                    .iter()
                    .map(i64::to_string)
                    .collect::<Vec<_>>()
                    .join(",");
                differs(name, ours, want);
            }
            "static" => {
                statics += 1;
                let mut p = rest.split('\t');
                let (base, field, want) = (p.next().unwrap(), p.next().unwrap(), p.next().unwrap());
                differs(base, py_option(ranges::static_field(Some(rec), base, field)), want);
            }
            other => panic!("the line {other}"),
        }
    }
    println!(
        "tables: limits {limits} of {}, scenario {scenario} of {}, crt {crt} of {}, inputs {inputs}, outside {outside}, static {statics}: {bad} differ",
        ranges::limits().len(),
        rec.scenario_limit_count(),
        ranges::crt_functions().len()
    );
    if limits != ranges::limits().len() || scenario != rec.scenario_limit_count() || crt != ranges::crt_functions().len() {
        bad += 1;
        println!("the tables' sizes differ");
    }
    bad
}
