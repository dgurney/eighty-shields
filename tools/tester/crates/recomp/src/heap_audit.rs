//! The heap audit's report (docs/re/heap.md): what the audit build's runs
//! (`golden audit`, tools/tester/crates/golden/src/audit.rs) logged of the reads
//! of heap bytes that nothing wrote since the heap handed them out or took them
//! back, by reading instruction.
//!
//! ```text
//! recomp heap-audit ../game_gog/Conquests/Civ3Conquests.exe <logs> \
//!     [--markdown out.md] [--out out.bin]
//! ```
//!
//! <logs> is a directory of the runs' heap logs, <session>.tsv (rc/audit.h,
//! `golden audit`'s <out>/heap). It lists the reading instructions with the
//! functions that called the reader, the blocks' sizes, where they were allocated,
//! the offsets read, and how often each session read them, and each reader's class
//! (docs/re/heap.md, "Classes"): what the C runtime's string functions read of a
//! string's last dword, what a copy carried over, what the host wrote to a file, or
//! else what data/heap-reads.toml says the poison experiment
//! (tools/tests/stack-poison.sh heap:<byte>) found.

use crate::args::Args;
use crate::audit::{Names, load_programs, total, tsv_files};
use crate::bail;
use crate::map;
use crate::overrides::parse_table;
use crate::report::write_value;
use crate::util::{
    FxMap, FxSet, OrdMap, RecompileError, Res, commas, data_dir, os_error, path_str, read_text,
    stem,
};
use crate::value::Value;
use iced_x86::{Mnemonic as M, OpKind as OK};
use std::collections::{BTreeMap, BTreeSet};

/// The C runtime's functions that read a string a dword at a time, and so the
/// bytes of its last dword past the terminator, which their results do not depend
/// on: a reader of theirs is one when the unset bytes it reads are always the last
/// of a dword whose first byte was written.
const STRING_SCANS: [&str; 11] = [
    "strlen", "strcpy", "strcat", "_strncat", "strchr", "strrchr", "strstr", "strcmp", "strncpy",
    "strncmp", "memchr",
];

/// The reads of one instruction (host: of one call of host code).
#[derive(Default)]
struct Read {
    function: u64,
    ip: u64,
    host: bool,
    states: BTreeSet<String>,
    callers: BTreeSet<u64>,
    sites: BTreeSet<u64>,
    sizes: BTreeSet<i64>,
    offsets: BTreeSet<i64>,
    // bytes of the block outside its size: of its last dword past it, or a debug
    // heap's header (offsets below 0) and guard (rc/audit.h, HeapRole::debug_alloc)
    past_end: bool,
    within: bool, // bytes within the block's size
    inside: bool,   // runs that are not the last bytes of a read that has others
    counts: OrdMap<String, i64>,
}

type Logs = (BTreeMap<(u64, bool), Read>, OrdMap<String, i64>);

fn load_logs(paths: &[String]) -> Res<Logs> {
    let mut reads: BTreeMap<(u64, bool), Read> = BTreeMap::new();
    let mut blocks: OrdMap<String, i64> = OrdMap::new();
    for path in paths {
        let session = stem(path).to_string();
        for line in read_text(path)?.split_inclusive('\n') {
            let bad = |e: &dyn std::fmt::Display| RecompileError(format!("{path}: {e}"));
            if let Some(rest) = line.strip_prefix("# blocks ") {
                let n = rest.split_whitespace().next().unwrap_or("");
                blocks.insert(session.clone(), n.parse().map_err(|e| bad(&e))?);
            }
            if line.starts_with('#') || line.trim().is_empty() {
                continue;
            }
            let f: Vec<&str> = line.trim_end_matches('\n').split('\t').collect();
            if f[0] != "heap" {
                bail!("{path}: not a heap audit log line: {}", line.trim());
            }
            let (state, by) = (f[1], f[2]);
            let hex = |k: usize| u64::from_str_radix(f[k], 16).map_err(|e| bad(&e));
            let dec = |k: usize| f[k].parse::<i64>().map_err(|e| bad(&e));
            let (func, ip, caller, site) = (hex(3)?, hex(4)?, hex(5)?, hex(6)?);
            let (size, offset, run, pos, read, n) =
                (dec(7)?, dec(8)?, dec(9)?, dec(10)?, dec(11)?, dec(12)?);
            let host = by == "host";
            let r = reads.entry((ip, host)).or_insert_with(|| Read {
                function: func,
                ip,
                host,
                ..Read::default()
            });
            if pos == 0 || pos + run != read {
                r.inside = true;
            }
            r.states.insert(state.to_string());
            r.callers.insert(caller);
            if site != 0 {
                r.sites.insert(site);
                r.sizes.insert(size);
                r.offsets.extend(offset..offset + run);
                if offset < size && offset + run > 0 {
                    r.within = true;
                }
                if offset < 0 || offset + run > size {
                    r.past_end = true;
                }
            }
            *r.counts.entry_or(session.clone(), || 0) += n;
        }
    }
    Ok((reads, blocks))
}

/// data/heap-reads.toml's classes of the readers, by instruction.
pub fn classes() -> Res<FxMap<u64, String>> {
    let path = reads_path();
    let table =
        parse_table(&read_text(&path)?).map_err(|e| RecompileError(format!("{path}: {e}")))?;
    let mut out = FxMap::default();
    for (class, ips) in &table {
        for ip in ips
            .as_array()
            .into_iter()
            .flatten()
            .filter_map(toml::Value::as_integer)
        {
            out.insert(ip as u64, class.clone());
        }
    }
    Ok(out)
}

fn reads_path() -> String {
    path_str(&data_dir().join("heap-reads.toml"))
}

/// The report of the runs of the exe, whose jgl.dll is next to it.
pub fn report(exe: &str, logs: &str) -> Res<Value> {
    let progs = load_programs(exe)?;
    let names = Names::new(&progs)?;
    let paths = tsv_files(logs);
    if paths.is_empty() {
        bail!("{logs} has no heap logs (<session>.tsv)");
    }
    let (reads, blocks) = load_logs(&paths)?;
    let sessions: Vec<Value> = paths.iter().map(|p| Value::from(stem(p))).collect();
    let known = classes()?;
    let where_ = |ip: u64| {
        if ip != 0 {
            names.where_(ip)
        } else {
            "host code".to_string()
        }
    };
    // A call by its return address, as the call's `function+offset`.
    let site = |ret: u64| {
        if ret != 0 {
            where_(ret - 1)
        } else {
            "unknown".to_string()
        }
    };
    // `and m, 0` or `or m, -1`: what it reads it replaces whole.
    let overwrites = |ip: u64| -> bool {
        let Some(ins) = names.prog(ip).decode(ip) else {
            return false;
        };
        if ins.i.op_count() != 2 || ins.i.op0_kind() != OK::Memory {
            return false;
        }
        if !matches!(
            ins.i.op1_kind(),
            OK::Immediate8
                | OK::Immediate32
                | OK::Immediate8to32
                | OK::Immediate16
                | OK::Immediate8to16
        ) {
            return false;
        }
        let bits = 8 * ins.i.memory_size().size() as u32;
        let ones: u64 = if bits >= 64 {
            u64::MAX
        } else {
            (1u64 << bits) - 1
        };
        let v = ins.i.immediate(1) & ones;
        (ins.mn() == M::And && v == 0) || (ins.mn() == M::Or && v == ones)
    };
    let read_class = |r: &Read| -> String {
        if let Some(c) = known.get(&r.ip) {
            return c.clone();
        }
        if r.host {
            return "written to a file".into();
        }
        if overwrites(r.ip) {
            return "overwritten".into();
        }
        if r.states.iter().all(|s| s.ends_with("-copied")) {
            return "copied".into();
        }
        let name = names.name(r.function as u32);
        if STRING_SCANS.contains(&name.as_str()) && !r.inside {
            return "string's last dword".into();
        }
        "unclassified".into()
    };
    let mut rows: Vec<Value> = Vec::new();
    for ((ip, host), r) in &reads {
        let at = if *host {
            format!("{} (host)", where_(*ip))
        } else {
            where_(*ip)
        };
        let callers: BTreeSet<String> = r.callers.iter().map(|c| site(*c)).collect();
        let sites: BTreeSet<String> = r.sites.iter().map(|s| site(*s)).collect();
        rows.push(map! {
            "function" => r.function as i64,
            "name" => if r.function != 0 { names.name(r.function as u32) } else { "host code".to_string() },
            "ip" => *ip as i64, "at" => at, "host" => *host,
            "states" => r.states.iter().cloned().collect::<Vec<_>>(),
            "callers" => callers.into_iter().collect::<Vec<_>>(),
            "sites" => sites.into_iter().collect::<Vec<_>>(),
            "sizes" => r.sizes.iter().copied().collect::<Vec<_>>(),
            "offsets" => r.offsets.iter().copied().collect::<Vec<_>>(),
            "past_end" => r.past_end, "within" => r.within,
            "counts" => Value::Map(r.counts.iter().map(|(k, v)| (k.clone(), Value::from(*v))).collect()),
            "class" => read_class(r),
        });
    }
    let readers: FxSet<u64> = reads.keys().map(|(ip, _)| *ip).collect();
    let mut unknown: Vec<u64> = known
        .keys()
        .copied()
        .filter(|ip| !readers.contains(ip))
        .collect();
    if !unknown.is_empty() {
        unknown.sort_unstable();
        let list: Vec<String> = unknown.iter().map(|ip| format!("{ip:08x}")).collect();
        bail!(
            "{} classes readers that no run has: {}",
            reads_path(),
            list.join(", ")
        );
    }
    Ok(map! {
        "sessions" => Value::List(sessions),
        "blocks" => Value::Map(blocks.iter().map(|(k, v)| (k.clone(), Value::from(*v))).collect()),
        "reads" => Value::List(rows),
    })
}

/// Sorted offsets as ranges, the first n of them.
fn ranges_text(offsets: &[Value], n: usize) -> String {
    let mut spans: Vec<(i64, i64)> = Vec::new();
    for o in offsets {
        let o = o.int();
        match spans.last_mut() {
            Some(s) if o == s.1 + 1 => s.1 = o,
            _ => spans.push((o, o)),
        }
    }
    let hex = |v: i64| {
        if v < 0 {
            format!("-{:#x}", -v)
        } else {
            format!("{v:#x}")
        }
    };
    let text: Vec<String> = spans
        .iter()
        .map(|(lo, hi)| {
            if lo == hi {
                hex(*lo)
            } else {
                format!("{}-{}", hex(*lo), hex(*hi))
            }
        })
        .collect();
    let shown: Vec<&str> = text.iter().take(n).map(String::as_str).collect();
    shown.join(", ") + if text.len() > n { ", ..." } else { "" }
}

fn list_text(items: &[String], n: usize) -> String {
    let shown: Vec<&str> = items.iter().take(n).map(String::as_str).collect();
    shown.join("; ") + if items.len() > n { " ..." } else { "" }
}

pub fn markdown(rep: &Value) -> String {
    let mut out: Vec<String> = vec![
        "<!-- Generated by `recomp heap-audit` (tools/tester/crates/recomp/src/heap_audit.rs) from the heap audit's runs".into(),
        "     (`golden audit`); docs/re/heap.md explains it. Do not edit. -->".into(),
        String::new(),
        "# Heap audit: the reading sites".into(),
        String::new(),
    ];
    let rows = rep["reads"].list();
    let grand: i64 = rows.iter().map(|r| total(&r["counts"])).sum();
    let functions: FxSet<i64> = rows.iter().map(|r| r["function"].int()).collect();
    let block_total: i64 = rep["blocks"].entries().iter().map(|(_, v)| v.int()).sum();
    out.extend([
        format!(
            "Sessions: {}. {} blocks handed out; {} readers in {} functions read bytes nothing wrote, {} times. Classes: {}.",
            rep["sessions"].strs().join(", "),
            commas(block_total),
            rows.len(),
            functions.len(),
            commas(grand),
            crate::audit::classes_text(rows)
        ),
        String::new(),
        "Offsets are from the block's start; those at or past its size are of its last dword, or of jgl.dll's debug heap's guard, and those below 0 of that heap's header. A block is named by the call that allocated it (past `malloc`, `operator new` and their wrappers). *unset* bytes were never written since the block was handed out, *freed* ones since it was freed, *own* ones are the debug heap's header and guard of a live block; *-copied*, `rep movs` carried them from another block.".into(),
        String::new(),
        "| reader | called from | state | block sizes | allocated at | offsets | reads | sessions | class |".into(),
        "|---|---|---|---|---|---|---|---|---|".into(),
    ]);
    for r in rows {
        let sizes: Vec<String> = r["sizes"]
            .list()
            .iter()
            .map(|s| s.int().to_string())
            .collect();
        out.push(format!(
            "| `{}` | {} | {} | {} | {} | {} | {} | {} | {} |",
            r["at"].str(),
            list_text(&r["callers"].strs(), 3),
            r["states"].strs().join(", "),
            list_text(&sizes, 4),
            list_text(&r["sites"].strs(), 3),
            ranges_text(r["offsets"].list(), 6),
            commas(total(&r["counts"])),
            r["counts"].entries().len(),
            r["class"].str()
        ));
    }
    out.push(String::new());
    out.join("\n")
}

/// `recomp heap-audit`.
pub fn main(argv: &[String]) -> i32 {
    let mut args = Args::parse(argv, &["--markdown", "--out"], &[], &[]);
    let (exe, logs) = (args.positional(0, "exe"), args.positional(1, "logs"));
    args.finish(2);
    let run = || -> Res<()> {
        let r = report(&exe, &logs)?;
        println!(
            "{} readers of heap bytes nothing wrote",
            r["reads"].list().len()
        );
        if let Some(path) = args.value("--markdown") {
            std::fs::write(&path, markdown(&r)).map_err(|e| os_error(&e, &path))?;
        }
        if let Some(path) = args.value("--out") {
            write_value(&path, &r)?;
        }
        // A reader without a class is one the poison experiment and the code have
        // not been asked about yet (docs/re/heap.md, "What the game reads").
        let unclassified: Vec<String> = r["reads"]
            .list()
            .iter()
            .filter(|row| row["class"].str() == "unclassified")
            .map(|row| row["at"].str().to_string())
            .collect();
        if !unclassified.is_empty() {
            bail!(
                "readers without a class (tools/tester/data/heap-reads.toml): {}",
                unclassified.join(", ")
            );
        }
        Ok(())
    };
    match run() {
        Ok(()) => 0,
        Err(e) => {
            eprintln!("error: {e}");
            1
        }
    }
}
