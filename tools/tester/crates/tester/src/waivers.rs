//! The count of each table that lets a difference, an untested path or a value
//! outside the record pass (#393): tools/tester/data/waivers.txt holds them, and
//! every run, the unit tests and `civ3-tester waivers` hold the tables to it, so that
//! an addition shows in the same commit's change of the file. A rise is a new
//! waiver, which needs its evidence and its reviewer's eye.

use civ3_gen::toml::{self, Table, Value};
use civ3_gen_stubs::why::Why;
use civ3_recomp::overrides;
use civ3_recomp::util::{data_dir, path_str, read_text};
use std::collections::BTreeMap;
use std::path::Path;

/// A table's count, from the repository at its root.
type Count = fn(&Path) -> Result<usize, String>;

/// The tables, by the name waivers.txt gives them. A new table is a line here
/// and one in waivers.txt.
const TABLES: &[(&str, Count)] = &[
    ("known::KNOWN", |_| Ok(civ3_gen::known::KNOWN.len())),
    ("known::ALSO", |_| Ok(civ3_gen::known::ALSO.len())),
    ("consistent::QUEUED", |_| Ok(civ3_gen_stubs::consistent::QUEUED.len())),
    // The bytes of the network's messages that mp_message_send's stub leaves out
    // (crates/gen-stubs/src/messages.rs).
    ("messages::UNSET", |_| Ok(civ3_gen_stubs::messages::UNSET.len())),
    ("messages::TEXTS", |_| Ok(civ3_gen_stubs::messages::TEXTS.len())),
    ("messages::LAST_BYTES", |_| Ok(civ3_gen_stubs::messages::LAST_BYTES.len())),
    ("coverage::EXCEPTIONS", |_| Ok(crate::coverage::EXCEPTIONS.len())),
    ("coverage::EXCEPTIONS:blocks", |_| Ok(crate::coverage::EXCEPTIONS.iter().map(|e| e.blocks.len()).sum())),
    ("coverage::JGL_EXCEPTIONS", |_| Ok(crate::coverage::JGL_EXCEPTIONS.len())),
    ("coverage::JGL_EXCEPTIONS:blocks", |_| Ok(crate::coverage::JGL_EXCEPTIONS.iter().map(|e| e.blocks.len()).sum())),
    ("golden::save::UNSET", |_| Ok(civ3_golden::save::UNSET.iter().map(|(_, _, r)| r.len()).sum())),
    ("golden::save::NEVER_SET", |_| Ok(civ3_golden::save::NEVER_SET.len())),
    ("data/limits.toml", |_| Ok(data_table("limits.toml")?.items.len())),
    ("data/reached.toml", |_| Ok(civ3_recomp::reached::load().map_err(|e| e.0)?.len())),
    ("data/unrecorded.toml", |_| Ok(data_table("unrecorded.toml")?.items.len())),
    ("data/heap-reads.toml", |_| Ok(civ3_recomp::heap_audit::classes().map_err(|e| e.0)?.len())),
    ("data/stack-reads.toml", |_| addresses("stack-reads.toml")),
    ("data/reads.toml", |_| addresses("reads.toml")),
    ("data/dead-copies.toml", |_| Ok(civ3_recomp::emit::dead_copies().map_err(|e| e.0)?.len())),
    ("data/kept.toml:hand-written", |root| {
        Ok(civ3_gen_config::kept::load_kept(root).hand_written.values().filter(|k| !k.frame.is_empty() || !k.registers.is_empty()).count())
    }),
    ("civ3/overrides.toml:frame", |_| frames(&civ3_recomp::module::EXE, true)),
    ("civ3/overrides.toml:keeps", |_| frames(&civ3_recomp::module::EXE, false)),
    ("jgl/overrides.toml:frame", |_| frames(&civ3_recomp::module::JGL, true)),
    ("jgl/overrides.toml:keeps", |_| frames(&civ3_recomp::module::JGL, false)),
    // The spins of the original that hand-written code waits out (docs/ARCHITECTURE.md,
    // "Spins waited out"), a deviation each; jgl.dll's code has none (platform/timer.h).
    ("civ3/overrides.toml:waits", |_| waits(&civ3_recomp::module::EXE, false)),
    // The rounds of the original that hand-written code waits out where they repeat
    // (docs/ARCHITECTURE.md, "Repeated rounds waited out"), a deviation each; jgl.dll's
    // code has none (platform/window.h).
    ("civ3/overrides.toml:rounds", |_| waits(&civ3_recomp::module::EXE, true)),
    ("data/areas.toml:unreachable", |_| library_entries("areas.toml", "unreachable")),
    ("data/areas.toml:waivers", |_| library_entries("areas.toml", "waivers")),
    ("data/areas.toml:output", |_| library_entries("areas.toml", "output")),
    ("data/jgl-areas.toml:unreachable", |_| library_entries("jgl-areas.toml", "unreachable")),
    ("data/jgl-areas.toml:waivers", |_| library_entries("jgl-areas.toml", "waivers")),
    ("data/jgl-areas.toml:output", |_| library_entries("jgl-areas.toml", "output")),
    ("data/evidence-baseline.txt:civ3/overrides.toml", |_| baseline("civ3/overrides.toml")),
    ("data/evidence-baseline.txt:jgl/overrides.toml", |_| baseline("jgl/overrides.toml")),
    ("data/evidence-baseline.txt:limits.toml", |_| baseline("tools/tester/data/limits.toml")),
    ("data/evidence-baseline.txt:unrecorded.toml", |_| baseline("tools/tester/data/unrecorded.toml")),
    // The stubs of hand-written functions, every one global, by their reason (#394).
    ("gen-stubs:hand-written:world", |_| crate::stubs::count(Why::World)),
    ("gen-stubs:hand-written:answer", |_| crate::stubs::count(Why::Answer)),
    ("gen-stubs:hand-written:output", |_| crate::stubs::count(Why::Output)),
    ("gen-stubs:hand-written:host", |_| crate::stubs::count(Why::Host)),
    ("gen-stubs:hand-written:loop", |_| crate::stubs::count(Why::Loop)),
    ("gen-stubs:hand-written:start-up", |_| crate::stubs::count(Why::StartUp)),
    ("gen-stubs:hand-written:exit", |_| crate::stubs::count(Why::Exit)),
    ("gen-stubs:hand-written:heap", |_| crate::stubs::count(Why::Heap)),
    ("gen-stubs:hand-written:model", |_| crate::stubs::count(Why::Model)),
    ("gen-stubs:hand-written:paired", |_| crate::stubs::count(Why::Paired)),
    ("gen-stubs:hand-written:uncopyable", |_| crate::stubs::count(Why::Uncopyable)),
    ("gen-stubs:hand-written:unreached", |_| crate::stubs::count(Why::Unreached)),
];

fn data_table(name: &str) -> Result<Table, String> {
    Ok(toml::parse(&read_text(&path_str(&data_dir().join(name))).map_err(|e| e.0)?))
}

/// The entries of the lists of a table of classes (reads.toml's, stack-reads.toml's).
fn addresses(name: &str) -> Result<usize, String> {
    Ok(data_table(name)?.items.iter().filter_map(|(_, v)| v.as_array()).map(<[Value]>::len).sum())
}

/// The functions of a module's overrides.toml that keep the original's frame
/// (`frame = true`), or some of it (`keeps`).
fn frames(module: &civ3_recomp::module::Module, whole: bool) -> Result<usize, String> {
    let path = module.overrides();
    let table = overrides::load(&path).map_err(|e| e.0)?;
    Ok(table.values().filter(|ov| if whole { ov.frame } else { !ov.keeps_frame.is_empty() || !ov.keeps_registers.is_empty() }).count())
}

/// The waits of a module's overrides.toml, each a spin of the original waited out, or
/// with `rounds` each a round of the original waited out where it repeats.
fn waits(module: &civ3_recomp::module::Module, rounds: bool) -> Result<usize, String> {
    let table = overrides::load(&module.overrides()).map_err(|e| e.0)?;
    Ok(table.values().map(|ov| ov.waits.iter().filter(|w| w.is_round() == rounds).count()).sum())
}

/// The libraries' `unreachable` addresses, `waivers`' addresses and runs of the data
/// whose functions they waive (`at`, `held`), or `output` ranges of an areas table.
fn library_entries(name: &str, key: &str) -> Result<usize, String> {
    let table = data_table(name)?;
    let libraries = table.get("libraries").and_then(Value::as_table).into_iter().flat_map(|l| l.items.iter().map(|(_, v)| v));
    let count = |w: Option<&Table>, part: &str| w.and_then(|w| w.get(part)).and_then(Value::as_array).map_or(0, <[Value]>::len);
    Ok(libraries
        .filter_map(|lib| lib.as_table()?.get(key)?.as_array())
        .flatten()
        .map(|e| if key == "waivers" { count(e.as_table(), "at") + count(e.as_table(), "held") } else { 1 })
        .sum())
}

/// evidence-baseline.txt's lines of one table.
fn baseline(file: &str) -> Result<usize, String> {
    let text = read_text(&civ3_recomp::evidence::baseline_path()).map_err(|e| e.0)?;
    Ok(text.lines().filter(|l| l.split('\t').next() == Some(file)).count())
}

fn file_path(root: &Path) -> std::path::PathBuf {
    root.join("tools/tester/data/waivers.txt")
}

/// Each table's count now.
pub fn counts(root: &Path) -> Result<BTreeMap<String, usize>, String> {
    TABLES.iter().map(|(name, count)| Ok(((*name).to_owned(), count(root).map_err(|e| format!("{name}: {e}"))?))).collect()
}

/// waivers.txt's counts.
pub fn recorded(text: &str) -> Result<BTreeMap<String, usize>, String> {
    let mut out = BTreeMap::new();
    for line in text.lines().filter(|l| !l.trim().is_empty() && !l.starts_with('#')) {
        let Some((name, n)) = line.rsplit_once(' ').and_then(|(name, n)| Some((name, n.parse::<usize>().ok()?))) else {
            return Err(format!("waivers.txt: {line:?} is not <table> <count>"));
        };
        if out.insert(name.to_owned(), n).is_some() {
            return Err(format!("waivers.txt: {name} is there twice"));
        }
    }
    Ok(out)
}

/// Each difference between the counts and waivers.txt's, as a line to print.
pub fn differences(now: &BTreeMap<String, usize>, file: &BTreeMap<String, usize>) -> Vec<String> {
    let mut out = Vec::new();
    for (name, n) in now {
        match file.get(name) {
            Some(m) if m == n => {}
            Some(m) if n > m => out.push(format!(
                "{name}: {n} now, {m} in waivers.txt: {} new, each a waiver that needs its evidence and its reviewer's eye",
                n - m
            )),
            Some(m) => out.push(format!("{name}: {n} now, {m} in waivers.txt: lower the count")),
            None => out.push(format!("{name}: {n} now, not in waivers.txt")),
        }
    }
    for name in file.keys().filter(|k| !now.contains_key(*k)) {
        out.push(format!("{name}: in waivers.txt, but no such table"));
    }
    out
}

/// The tables against waivers.txt, as an error that names each difference.
pub fn check(root: &Path) -> Result<(), String> {
    let path = file_path(root);
    let text = std::fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))?;
    let wrong = differences(&counts(root)?, &recorded(&text)?);
    if wrong.is_empty() {
        return Ok(());
    }
    Err(format!(
        "the waiver tables' counts differ from {} (README.md, \"The waiver tables\"); `civ3-tester waivers --write` writes them:\n  {}",
        path.display(),
        wrong.join("\n  ")
    ))
}

/// waivers.txt's text with `now`'s counts: its header, then a line per table, sorted.
pub fn rewritten(text: &str, now: &BTreeMap<String, usize>) -> String {
    let mut out: String = text.lines().take_while(|l| l.starts_with('#') || l.trim().is_empty()).map(|l| format!("{l}\n")).collect();
    for (name, n) in now {
        out.push_str(&format!("{name} {n}\n"));
    }
    out
}

/// `civ3-tester waivers [--write]`.
pub fn main(argv: &[String], root: &Path) -> i32 {
    let write = match argv {
        [] => false,
        [w] if w == "--write" => true,
        _ => {
            eprintln!("usage: civ3-tester waivers [--write]");
            return 2;
        }
    };
    let path = file_path(root);
    let run = || -> Result<i32, String> {
        let text = std::fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))?;
        let now = counts(root)?;
        let file = recorded(&text)?;
        for (name, n) in &now {
            let was = file.get(name).map_or_else(|| "-".to_owned(), usize::to_string);
            println!("{name:<48} {n:>6} {was:>6}");
        }
        let wrong = differences(&now, &file);
        if !write {
            for w in &wrong {
                eprintln!("error: {w}");
            }
            return Ok(i32::from(!wrong.is_empty()));
        }
        std::fs::write(&path, rewritten(&text, &now)).map_err(|e| format!("{}: {e}", path.display()))?;
        for (name, n) in &now {
            let m = file.get(name).copied().unwrap_or(0);
            if *n > m {
                eprintln!("ROSE: {name}: {m} -> {n}: {} new, each a waiver that needs its evidence and its reviewer's eye", n - m);
            }
        }
        println!("wrote {}", path.display());
        Ok(0)
    };
    run().unwrap_or_else(|e| {
        eprintln!("error: {e}");
        1
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_count_file_holds_the_counts() {
        if let Err(e) = check(&crate::repo_root()) {
            panic!("{e}");
        }
    }

    #[test]
    fn a_difference_names_its_table_and_both_counts() {
        let file = recorded("# header\n\nb 2\na 3\n").unwrap();
        let now: BTreeMap<String, usize> = [("a".to_owned(), 4), ("b".to_owned(), 1), ("c".to_owned(), 0)].into();
        assert_eq!(
            differences(&now, &file),
            [
                "a: 4 now, 3 in waivers.txt: 1 new, each a waiver that needs its evidence and its reviewer's eye",
                "b: 1 now, 2 in waivers.txt: lower the count",
                "c: 0 now, not in waivers.txt",
            ]
        );
        assert_eq!(rewritten("# header\n\nb 2\na 3\n", &now), "# header\n\na 4\nb 1\nc 0\n");
        assert!(recorded("a 1\na 2\n").unwrap_err().contains("twice"));
        assert!(recorded("a\n").unwrap_err().contains("is not <table> <count>"));
    }
}
