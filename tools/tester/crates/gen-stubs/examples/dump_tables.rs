//! Prints every table entry that `Tables::base().finish(vec![])` holds, as text sorted by key, to compare with
//! what the Python's tables evaluate to.

use civ3_gen_stubs::answers::Returns;
use civ3_gen_stubs::files_stubs;
use civ3_gen_stubs::guest::{g, guest_snippet, Guest, RESULT};
use civ3_gen_stubs::helpers::Places;
use civ3_gen_stubs::tables::{Contribution, ImportStub, Tables};
use std::collections::BTreeMap;
use std::fmt::Write;

fn tuple_str(items: &[String]) -> String {
    format!("[{}]", items.join("|"))
}

fn returns(r: &Option<Returns>) -> String {
    match r {
        None => "None".to_string(),
        Some(r) => format!(
            "lo={} hi={} part={} values={:?} pointer={} null={} count={} why={}",
            r.lo, r.hi, r.part, r.values, r.pointer, r.null, r.count, r.why
        ),
    }
}

fn entry(out: &mut String, table: &str, key: &str, name: &str, g: &Guest) {
    let _ = writeln!(
        out,
        "{table} {key}\n nargs={} this={} callbacks={} recorded={} game={} depth={} saves={} bytes={:?}\n returns {}",
        g.nargs, g.this, tuple_str(&g.callbacks), g.recorded, g.game, g.depth, tuple_str(&g.saves), g.bytes,
        returns(&g.returns)
    );
    for line in &g.body {
        let _ = writeln!(out, " b {line}");
    }
    let plain = guest_snippet(name, g, None);
    let _ = writeln!(out, " snippet name={} answers={}", plain.name, plain.answers);
    for line in &plain.lines {
        let _ = writeln!(out, " s {line}");
    }
    // A tag where generate gives one: a game stub's label is a test's, its tag the function's.
    let tagged = guest_snippet(&format!("G_{name}"), g, Some(name));
    let _ = writeln!(out, " tagged name={} answers={}", tagged.name, tagged.answers);
    for line in &tagged.lines {
        let _ = writeln!(out, " t {line}");
    }
}

fn leak(s: &str) -> &'static str {
    Box::leak(s.to_string().into_boxed_str())
}

fn numbers(s: &str) -> Vec<i64> {
    s.split(',').filter(|x| !x.is_empty()).map(|x| x.parse().unwrap()).collect()
}

/// Reads what a scratch script wrote of the Python modules' additions, tab separated: a line per
/// entry and one per body line. It stands in for the module crates to prove finish()'s order.
fn read_contributions(path: &str) -> Vec<Contribution> {
    let text = std::fs::read_to_string(path).unwrap();
    let mut out: Vec<Contribution> = Vec::new();
    let mut module = String::new();
    let mut entries: Vec<(String, String, Guest)> = Vec::new();
    let mut owners: Vec<String> = Vec::new();
    for line in text.lines() {
        let f: Vec<&str> = line.split('\t').collect();
        match f[0] {
            "M" => module = f[1].to_string(),
            "b" => entries.last_mut().unwrap().2.body.push(f[1..].join("\t")),
            "E" => {
                let mut x = g(f[3].parse().unwrap(), Vec::new()).this_if(f[4] == "1").recorded_if(f[5] == "1");
                x.game = f[6] == "1";
                x.depth = f[7] == "1";
                x.bytes = numbers(f[8]);
                x.callbacks = f[9].split(',').filter(|s| !s.is_empty()).map(String::from).collect();
                x.saves = f[10].split(',').filter(|s| !s.is_empty()).map(String::from).collect();
                if f[11] != "-" {
                    let r: Vec<&str> = f[11].split('\x1f').collect();
                    x.returns = Some(Returns {
                        lo: r[0].parse().unwrap(),
                        hi: r[1].parse().unwrap(),
                        part: leak(r[2]),
                        values: Box::leak(numbers(r[3]).into_boxed_slice()),
                        pointer: r[4] == "1",
                        null: r[5] == "1",
                        count: leak(r[6]),
                        why: leak(r[7]),
                    });
                }
                entries.push((f[1].to_string(), f[2].to_string(), x));
                owners.push(module.clone());
            }
            _ => panic!("no line {line}"),
        }
    }
    for ((field, key, x), module) in entries.into_iter().zip(owners) {
        let at = out.iter().position(|c| c.module == module).unwrap_or_else(|| {
            out.push(Contribution { module: leak(&module), ..Default::default() });
            out.len() - 1
        });
        let c = &mut out[at];
        match field.as_str() {
            "game_stubs" => c.game_stubs.push((key, x)),
            "callbacks" => c.callbacks.push((key, x)),
            "import_stubs" => c.import_stubs.push((key, x)),
            _ => {
                let (test, name) = key.split_once('/').unwrap();
                if !c.test_import_stubs.iter().any(|(t, _)| t == test) {
                    c.test_import_stubs.push((test.to_string(), Vec::new()));
                }
                let own = c.test_import_stubs.iter_mut().find(|(t, _)| t == test).unwrap();
                own.1.push((name.to_string(), ImportStub::Fixed(x)));
            }
        }
    }
    out
}

fn main() {
    let contributions = std::env::args().nth(1).map_or(Vec::new(), |path| read_contributions(&path));
    let t = Tables::base().finish(contributions);
    let places: Places = [("_locktable".to_string(), 0x123000), ("registry_civ3_key".to_string(), 0x777000)]
        .into_iter()
        .collect();
    let mut out = String::new();
    let stubs: BTreeMap<i64, &String> = t.stubs.iter().map(|(a, n)| (*a, n)).collect();
    for (a, n) in stubs {
        let _ = writeln!(out, "STUBS {a:08x} {n}");
    }
    for (table, map) in [("GAME_STUBS", &t.game_stubs), ("CALLBACKS", &t.callbacks), ("IMPORT_STUBS", &t.import_stubs)] {
        let sorted: BTreeMap<&String, &Guest> = map.iter().map(|(k, g)| (k, g)).collect();
        for (k, g) in sorted {
            entry(&mut out, table, k, k, g);
        }
    }
    let tests: BTreeMap<&String, _> = t.test_import_stubs.iter().map(|(k, v)| (k, v)).collect();
    for (test, own) in tests {
        let sorted: BTreeMap<&String, _> = own.iter().map(|(k, v)| (k, v)).collect();
        for (name, stub) in sorted {
            entry(&mut out, "TEST_IMPORT_STUBS", &format!("{test}/{name}"), name, &stub.guest(&places));
        }
    }
    // Each table's order, for what is in both.
    for (table, keys) in [
        ("GAME_STUBS", t.game_stubs.iter().map(|(k, _)| k.clone()).collect::<Vec<_>>()),
        ("CALLBACKS", t.callbacks.iter().map(|(k, _)| k.clone()).collect()),
        ("IMPORT_STUBS", t.import_stubs.iter().map(|(k, _)| k.clone()).collect()),
    ] {
        let _ = writeln!(out, "ORDER {table} {}", keys.join(" "));
    }
    let keys: Vec<String> = t.stubs.iter().map(|(a, _)| format!("{a:08x}")).collect();
    let _ = writeln!(out, "ORDER STUBS {}", keys.join(" "));
    for last in [0x20000014i64, 0x1234] {
        let _ = write!(out, "HEADER {last:#x}\n{}", files_stubs::header(last));
        let bodies = files_stubs::stub_bodies(last, &RESULT);
        for (name, (body, nargs)) in bodies.iter() {
            let _ = writeln!(out, "BODIES {last:#x} {name} {nargs}");
            for line in body {
                let _ = writeln!(out, " b {line}");
            }
        }
    }
    let mut files = civ3_gen_stubs::tables::process_files();
    files.sort();
    let _ = writeln!(out, "PROCESS {}", files.join(" "));
    print!("{out}");
}
