//! Prints what this crate reads and works out as text, for `cmp` with the same
//! text from the recompiler's Python: `config_dump <programs dump> <repo root>
//! <file of the stubs' entries, in hex> <directory of bad TOMLs>`.

use civ3_gen::program::{Program, read_dump};
use civ3_gen::state::py_hex;
use civ3_gen::toml::{Table, Value};
use civ3_gen_config::frame::{self, Exposure};
use civ3_gen_config::kept::{load_kept, masked_readers};
use civ3_gen_config::libraries::{crt, load_areas};
use civ3_gen_config::overrides::{self, Override, by_entry, frame_keeps, frame_tables, game_toml, noreturn_of, popped, tail_popped, test_toml};
use civ3_gen_config::registers::{self, SiteKind, analyze, read_sites};
use std::collections::HashSet;
use std::fmt::Write as _;
use std::path::Path;
use std::time::Instant;

fn join<T>(v: &[T], f: impl Fn(&T) -> String) -> String {
    v.iter().map(f).collect::<Vec<_>>().join(";")
}

fn ranges(v: &[(i64, i64)]) -> String {
    join(v, |(o, n)| format!("{o}:{n}"))
}

fn line(ov: &Override) -> String {
    format!(
        "{} {:x} args={} returns={} rec={} globals={} thread={} frame={} kf={} kr={} prec={} nr={} test={} level={} dropped={} strays={} dead={} constants={} states={} heap={}",
        ov.name,
        ov.entry,
        ov.args.join(";"),
        ov.returns,
        ov.recompiled as u8,
        join(&ov.globals, |(g, k)| format!("{g}={k}")),
        join(&ov.thread, |(o, k)| format!("{o}={k}")),
        ov.frame as u8,
        ranges(&ov.keeps_frame),
        ov.keeps_registers.join(";"),
        join(&ov.precision, |p| p.to_string()),
        ov.noreturn as u8,
        ov.test,
        ov.level,
        ov.dropped as u8,
        join(&ov.strays, |p| py_hex(*p)),
        ov.dead_args as u8,
        join(&ov.constants, |p| py_hex(*p)),
        ov.states,
        ov.heap,
    )
}

fn value(out: &mut String, path: &str, v: &Value) {
    match v {
        Value::Table(t) => table(out, path, t),
        Value::Array(a) => {
            writeln!(out, "{path} [{}", a.len()).unwrap();
            for (k, x) in a.iter().enumerate() {
                value(out, &format!("{path}/{k}"), x);
            }
        }
        Value::Int(v) => writeln!(out, "{path} {v}").unwrap(),
        Value::Bool(v) => writeln!(out, "{path} {}", *v as u8).unwrap(),
        Value::Str(s) => writeln!(out, "{path} {s}").unwrap(),
        Value::Float(v) => writeln!(out, "{path} {v}").unwrap(),
    }
}

fn table(out: &mut String, path: &str, t: &Table) {
    for (k, v) in &t.items {
        value(out, &format!("{path}/{k}"), v);
    }
}

fn dump_registers(out: &mut String, prog: &Program) {
    let t = Instant::now();
    let res = analyze(prog);
    eprintln!("{}: analyze {:?}, {} sites", prog.exe, t.elapsed(), res.sites.len());
    writeln!(out, "== registers {}", prog.exe).unwrap();
    writeln!(out, "indirect_reads {:x}", res.indirect_reads).unwrap();
    for f in &prog.functions {
        writeln!(out, "ret {:x} {:x}", f.entry, res.ret[&f.entry]).unwrap();
    }
    for s in &res.sites {
        let (kind, target) = match s.kind {
            SiteKind::Direct => ("direct", format!("{:x}", s.target)),
            SiteKind::Import => ("import", prog.img.imports[s.target as usize].name.clone()),
            SiteKind::Indirect => ("indirect", String::new()),
        };
        writeln!(out, "site {:x} {:x} {:x} {kind} {target} {:x} {:x}", s.caller, s.ip, s.next, s.after.0, s.after.1).unwrap();
    }
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let programs = read_dump(&std::fs::read(&args[1]).unwrap());
    let root = Path::new(&args[2]);
    let stubs: Vec<u32> = std::fs::read_to_string(&args[3]).unwrap().lines().map(|l| u32::from_str_radix(l, 16).unwrap()).collect();
    let prog = &programs[0];
    let mut out = String::new();

    let t = Instant::now();
    let game = overrides::load(&game_toml(root));
    let test_only = overrides::load(&test_toml(root));
    eprintln!("load {:?}", t.elapsed());
    for (name, table) in [("game", &game), ("test", &test_only)] {
        writeln!(out, "== overrides {name}").unwrap();
        for ov in &table.items {
            writeln!(out, "{}", line(ov)).unwrap();
        }
        writeln!(out, "== sorted {name}").unwrap();
        for ov in table.sorted() {
            writeln!(out, "{:x}", ov.entry).unwrap();
        }
    }
    let kept = load_kept(root);
    overrides::check_test_only(root, &game, &test_only);
    for ov in game.items.iter().filter(|ov| !ov.recompiled && !ov.frame && !ov.dropped) {
        overrides::check_keeps(&game_toml(root), ov, &kept);
    }
    writeln!(out, "== kept").unwrap();
    let mut names: Vec<&String> = kept.hand_written.keys().collect();
    names.sort();
    for n in names {
        let e = &kept.hand_written[n];
        writeln!(out, "{n} {} {}", ranges(&e.frame), e.registers.join(";")).unwrap();
    }
    let mut entries: Vec<&u32> = kept.recompiled.keys().collect();
    entries.sort();
    for a in entries {
        writeln!(out, "{a:x} {}", ranges(&kept.recompiled[a])).unwrap();
    }
    writeln!(out, "== frame_keeps").unwrap();
    for (va, r) in frame_keeps(&[&game, &test_only]).iter() {
        writeln!(out, "{va:x} {}", ranges(r)).unwrap();
    }
    let t = Instant::now();
    let tables = frame_tables(prog, &game, &test_only, &kept);
    eprintln!("frame_tables {:?}", t.elapsed());
    writeln!(out, "== keeps").unwrap();
    for (va, (end, r)) in tables.keeps.iter() {
        writeln!(out, "{va:x} {end} {}", ranges(r)).unwrap();
    }
    writeln!(out, "== read").unwrap();
    let mut read: Vec<_> = tables.read.iter().collect();
    read.sort_by_key(|(va, _)| **va);
    for (va, r) in read {
        writeln!(out, "{va:x} {}", ranges(r)).unwrap();
    }
    let merged = by_entry(&game, &test_only);
    let noreturn = noreturn_of(&merged);
    let mut sorted_noreturn: Vec<&u32> = noreturn.iter().collect();
    sorted_noreturn.sort();
    writeln!(out, "== noreturn {sorted_noreturn:x?}").unwrap();
    writeln!(out, "== popped").unwrap();
    for f in &prog.functions {
        match popped(prog, f, &noreturn) {
            Ok(n) => writeln!(out, "{:x} {n}", f.entry).unwrap(),
            Err(e) => writeln!(out, "{:x} ERR {e}", f.entry).unwrap(),
        }
    }

    writeln!(out, "== tail_popped").unwrap();
    for f in &prog.functions {
        match tail_popped(prog, f, &noreturn) {
            Ok(n) => writeln!(out, "{:x} {n}", f.entry).unwrap(),
            Err(e) => writeln!(out, "{:x} ERR {e}", f.entry).unwrap(),
        }
    }

    for p in &programs {
        dump_registers(&mut out, p);
    }
    let res = analyze(prog);
    let areas = load_areas(root);
    writeln!(out, "== read_sites").unwrap();
    for (va, list) in read_sites(&res, crt(&areas)).iter() {
        writeln!(out, "{va:x} {}", join(list, |(o, al)| format!("{}:{}", py_hex(*o), *al as u8))).unwrap();
    }
    writeln!(out, "== parts").unwrap();
    for parts in 0..512u64 {
        let names = registers::names(parts);
        writeln!(out, "{parts} {} {}", names.join(";"), registers::parse(&names)).unwrap();
    }
    for parts in 0..8u64 {
        writeln!(out, "{parts} {:x}", registers::part_bits(parts)).unwrap();
    }

    let t = Instant::now();
    let mut exposure = Exposure::new(prog, &tables.read, frame::ends(&noreturn, &game));
    writeln!(out, "== exposure stubs").unwrap();
    for va in &stubs {
        let reaches = exposure.reaches(*va);
        let of = exposure.of(*va);
        writeln!(out, "{va:x} {} {}", reaches as u8, Exposure::names(of).join(";")).unwrap();
    }
    eprintln!("exposure of the stubs {:?}", t.elapsed());
    writeln!(out, "== exposure all").unwrap();
    let t = Instant::now();
    for f in &prog.functions {
        let reaches = exposure.reaches(f.entry);
        let of = exposure.of(f.entry);
        writeln!(out, "{:x} {} {of}", f.entry, reaches as u8).unwrap();
    }
    eprintln!("exposure of all {:?}", t.elapsed());
    // The real `read` has few frames with bytes, so these take the paths of the
    // saves' depths: a third lacks `kept`, a third has none, a third some.
    let mut made = std::collections::HashMap::new();
    for f in &prog.functions {
        match f.entry % 3 {
            0 => {}
            1 => {
                made.insert(f.entry, Vec::new());
            }
            _ => {
                made.insert(f.entry, vec![(-8, 4), (-16, 4), (-40, 8), (-100, 2)]);
            }
        }
    }
    let mut exposure = Exposure::new(prog, &made, frame::ends(&noreturn, &game));
    writeln!(out, "== exposure made").unwrap();
    for f in &prog.functions {
        let reaches = exposure.reaches(f.entry);
        let of = exposure.of(f.entry);
        writeln!(out, "{:x} {} {of}", f.entry, reaches as u8).unwrap();
    }

    let t = Instant::now();
    let n = overrides::game_names(root, &prog.img);
    eprintln!("game_names {:?}", t.elapsed());
    writeln!(out, "== names").unwrap();
    for (k, a) in n.globals.iter() {
        writeln!(out, "global {k} {a:x}").unwrap();
    }
    for (k, (dll, a)) in n.imports.iter() {
        writeln!(out, "import {k} {dll} {a:x}").unwrap();
    }
    for (k, a) in n.sizes.iter() {
        writeln!(out, "size {k} {a:x}").unwrap();
    }
    for (k, a) in n.entries.iter() {
        writeln!(out, "entry {k} {a:x}").unwrap();
    }
    writeln!(out, "== header").unwrap();
    out.push_str(&overrides::header(&n, "the proof"));
    writeln!(out, "== masked").unwrap();
    for a in masked_readers(root) {
        writeln!(out, "{a:x}").unwrap();
    }
    writeln!(out, "== areas {:x?}", crt(&areas)).unwrap();
    table(&mut out, "", &areas);

    writeln!(out, "== bad").unwrap();
    let mut bad: Vec<_> = std::fs::read_dir(&args[4]).unwrap().map(|e| e.unwrap().path().to_string_lossy().into_owned()).collect();
    bad.sort();
    for path in bad {
        let text = std::fs::read_to_string(&path).unwrap();
        match overrides::load_text(&path, &text) {
            Ok(t) => {
                let lines: HashSet<String> = t.items.iter().map(line).collect();
                let mut lines: Vec<String> = lines.into_iter().collect();
                lines.sort();
                writeln!(out, "{path} OK {}", lines.join(" | ")).unwrap();
            }
            Err(e) => writeln!(out, "{path} ERR {e}").unwrap(),
        }
    }
    print!("{out}");
}
