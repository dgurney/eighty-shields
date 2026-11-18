//! The stack audit's runs (docs/re/stack.md, "The runs"; docs/re/heap.md):
//!
//!   golden audit [--verdict] [--no-cache] [--sessions=<session>,...] <build> <out>
//!
//! plays the audit's sessions (`golden list --audit`: the golden master's, then a
//! load-<save> for each save of saves/) on a build configured with -DCIV3_STACK_AUDIT=ON
//! (and, for the original's reads alone, -DCIV3_OVERRIDES=OFF, which the heap audit
//! needs), and keeps in <out> each session's stack audit log as <session>.tsv and its
//! heap audit's as heap/<session>.tsv, the saved games it makes in saves/ (as `golden`
//! names them, a load-<save>'s as <session>.SAV) and its hashes, memory hashes too, in
//! golden.txt. `recomp audit` and `recomp heap-audit` read the logs.
//!
//! --verdict plays them for the poison experiment (tools/tests/stack-poison.sh) alone:
//! the saves and the value and screen hashes that tell whether the audits' poison
//! options (CIV3R_STACK_AUDIT_POISON, docs/re/stack.md; CIV3R_HEAP_AUDIT_POISON,
//! docs/re/heap.md) changed the game, without the logs, which the runtime then keeps no
//! per-byte detail for (rc/audit.h), and the memory hashes, which poison changes
//! wherever it writes and which take most of the audit's time.
//!
//! Each session's results are kept in ~/.cache/civ3-remaster/audit ($XDG_CACHE_HOME if
//! set) by their key (key.rs), and a session whose key is there takes them instead of
//! playing: a session or a save added plays only that one, and a new hand-written
//! function none, the audit build having no overrides, so that only `recomp audit
//! --kept` has to run. What the last runs of all the sessions used stays; a run of
//! some (--sessions) takes and files entries but leaves what stays to those.
//! --no-cache plays them all and keeps nothing, for tools/tests/stack-bisect.sh,
//! whose ranges' poisons would each make an entry that no other run takes.

use crate::play::{self, Job, LogDirs, Options, Report};
use crate::sessions::{self, Session};
use crate::{absolute, base_options, check, die, heavy, key, names_of, repo_root, selected, Work};
use std::io::Write;
use std::path::{Path, PathBuf};

/// The entries of this many runs' lists stay in the cache, the rest goes.
const RUNS_KEPT: usize = 8;

fn io<T>(path: &Path, r: std::io::Result<T>) -> Result<T, String> {
    r.map_err(|e| format!("{}: {e}", path.display()))
}

fn copy_tree(from: &Path, to: &Path) -> Result<(), String> {
    io(to, std::fs::create_dir_all(to))?;
    for e in io(from, std::fs::read_dir(from))? {
        let e = io(from, e)?;
        let (src, dst) = (e.path(), to.join(e.file_name()));
        if io(&src, e.file_type())?.is_dir() {
            copy_tree(&src, &dst)?;
        } else {
            io(&src, std::fs::copy(&src, &dst))?;
        }
    }
    Ok(())
}

/// Where a session that plays leaves its results, which are filed in the cache and
/// copied to <out> from there.
fn stage(work: &Path, s: &Session) -> PathBuf {
    work.join("stage").join(&s.name)
}

/// Its results as a cache entry has them, from what `golden` left: the one game a
/// load-<save> saves is <session>.SAV, as its log is <session>.tsv.
fn finish(s: &Session, dir: &Path, r: &Report) -> Result<(), String> {
    let mut text = String::new();
    for l in &r.lines {
        text.push_str(l);
        text.push('\n');
    }
    let path = dir.join("golden.txt");
    io(&path, std::fs::write(&path, text))?;
    if s.name.starts_with(sessions::LOAD) {
        let saves = dir.join("saves");
        let from = saves.join(format!("{}-saved.SAV", s.name));
        io(&from, std::fs::rename(&from, saves.join(format!("{}.SAV", s.name))))?;
    }
    Ok(())
}

/// Files the session's results under `key`, whole or not at all, so that a run reading
/// the cache never sees an entry half made.
fn file(cache: &Path, key: &str, dir: &Path) -> Result<(), String> {
    let tmp = cache.join(format!(".tmp.{key}.{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&tmp);
    copy_tree(dir, &tmp)?;
    let entry = cache.join(key);
    if entry.exists() {
        let _ = std::fs::remove_dir_all(&tmp);
        return Ok(());
    }
    io(&entry, std::fs::rename(&tmp, &entry))
}

/// Keeps the entries that the last RUNS_KEPT runs' lists name: a run's list is
/// written before it reads any, so that those of a run going on beside it stay.
fn evict(cache: &Path) -> Result<(), String> {
    let runs = cache.join("runs");
    let mut lists: Vec<(std::time::SystemTime, PathBuf)> = Vec::new();
    for e in io(&runs, std::fs::read_dir(&runs))?.flatten() {
        if !e.file_name().to_string_lossy().starts_with('.') {
            let modified = e.metadata().and_then(|m| m.modified()).unwrap_or(std::time::UNIX_EPOCH);
            lists.push((modified, e.path()));
        }
    }
    lists.sort_by_key(|l| std::cmp::Reverse(l.0));
    let mut used = std::collections::HashSet::new();
    for (k, (_, path)) in lists.iter().enumerate() {
        if k >= RUNS_KEPT {
            let _ = std::fs::remove_file(path);
            continue;
        }
        used.extend(std::fs::read_to_string(path).unwrap_or_default().lines().map(str::to_owned));
    }
    for e in io(cache, std::fs::read_dir(cache))?.flatten() {
        let name = e.file_name().to_string_lossy().into_owned();
        // An entry that a run beside this one is making.
        if name != "runs" && !name.starts_with('.') && !used.contains(&name) {
            let _ = std::fs::remove_dir_all(e.path());
        }
    }
    Ok(())
}

pub fn main(argv: &[String]) -> i32 {
    let (mut verdict, mut cached, mut only) = (false, true, None);
    let mut positional = Vec::new();
    for a in argv {
        match a.as_str() {
            "--verdict" => verdict = true,
            "--no-cache" => cached = false,
            _ => {
                if let Some(v) = a.strip_prefix("--sessions=") {
                    only = Some(names_of(v));
                } else if a.starts_with("--") {
                    die(crate::USAGE);
                } else {
                    positional.push(a.clone());
                }
            }
        }
    }
    let [build, out] = positional.as_slice() else { die(crate::USAGE) };
    let (build, out) = (absolute(build), absolute(out));
    if check::cached(&build, "CIV3_STACK_AUDIT").as_deref() != Some("ON") {
        die(&format!("golden audit: {} is not a stack audit build (-DCIV3_STACK_AUDIT=ON)", build.display()));
    }
    // The logs are each session's own, which the options name; the poisons the game
    // takes from the environment.
    // SAFETY: no other thread runs yet.
    unsafe {
        std::env::remove_var("CIV3R_STACK_AUDIT");
        std::env::remove_var("CIV3R_HEAP_AUDIT");
    }
    let repo = repo_root();
    let all = sessions::audit(&repo).unwrap_or_else(|e| die(&e));
    let chosen = selected(&all, &only);
    let lock = heavy::acquire(&format!("golden audit {}", argv.join(" ")), &[&out]);
    let result = run(&repo, &build, &out, &chosen, verdict, cached, only.is_none());
    heavy::release(lock);
    match result {
        Ok(failed) => i32::from(failed),
        Err(e) => die(&e),
    }
}

/// `listed`: a run of all the sessions, which lists its keys and evicts the rest; a
/// run of some of them would push the whole runs' lists out.
fn run(repo: &Path, build: &Path, out: &Path, chosen: &[&Session], verdict: bool, cached: bool, listed: bool) -> Result<bool, String> {
    for d in ["heap", "saves"] {
        let _ = std::fs::remove_dir_all(out.join(d));
    }
    if out.exists() {
        for e in io(out, std::fs::read_dir(out))?.flatten() {
            let n = e.file_name().to_string_lossy().into_owned();
            if n.ends_with(".tsv") || n == "golden.txt" {
                io(&e.path(), std::fs::remove_file(e.path()))?;
            }
        }
    }
    for d in ["heap", "saves"] {
        io(out, std::fs::create_dir_all(out.join(d)))?;
    }
    let work = Work::new();
    let base = Options {
        work: work.0.join("play"),
        memory: !verdict,
        unset: std::env::var("GOLDEN_UNSET").is_ok_and(|v| v == "ignore"),
        fresh: true,
        logs: LogDirs::default(),
        ..base_options(repo, &work.0)
    };
    io(&base.work, std::fs::create_dir_all(&base.work))?;

    // A poison's range is a poison option too.
    let var = |n: &str| std::env::var(n).unwrap_or_default();
    let mode = format!(
        "stack-audit {} stack-poison={} stack-poison-at={} heap-poison={} heap-poison-sites={} golden-unset={}",
        if verdict { "verdict" } else { "logs" },
        var("CIV3R_STACK_AUDIT_POISON"), var("CIV3R_STACK_AUDIT_POISON_AT"),
        var("CIV3R_HEAP_AUDIT_POISON"), var("CIV3R_HEAP_AUDIT_POISON_SITES"), var("GOLDEN_UNSET"),
    );
    let cache = cached.then(|| {
        let home = std::env::var_os("XDG_CACHE_HOME").filter(|v| !v.is_empty()).map_or_else(
            || PathBuf::from(std::env::var_os("HOME").unwrap_or_default()).join(".cache"),
            PathBuf::from,
        );
        home.join("civ3-remaster/audit")
    });
    // Each session's place in the cache, and whether it is there already: whole, with
    // its log, or without logs its hashes.
    let mut keys: Vec<Option<String>> = vec![None; chosen.len()];
    let mut kept = vec![false; chosen.len()];
    if let Some(cache) = &cache {
        let found = key::sessions(build, &base.game, &mode, chosen, repo, &work.0)?;
        keys = found.into_iter().map(|(_, k)| Some(k)).collect();
        if listed {
            let runs = cache.join("runs");
            io(&runs, std::fs::create_dir_all(&runs))?;
            let list: String = keys.iter().flatten().map(|k| format!("{k}\n")).collect();
            let tmp = runs.join(format!(".tmp.{}", std::process::id()));
            io(&tmp, std::fs::write(&tmp, &list))?;
            let path = runs.join(crate::save::sha256(list.as_bytes()));
            io(&path, std::fs::rename(&tmp, &path))?;
        }
        for (k, s) in chosen.iter().enumerate() {
            let whole = if verdict { "golden.txt".to_owned() } else { format!("{}.tsv", s.name) };
            kept[k] = cache.join(keys[k].as_ref().unwrap()).join(whole).is_file();
        }
        println!("{} of {} sessions' results from earlier runs ({})", kept.iter().filter(|k| **k).count(), chosen.len(), cache.display());
    }

    // The rest play, each with its own folders for its logs and saves.
    let missing: Vec<usize> = (0..chosen.len()).filter(|k| !kept[*k]).collect();
    let mut options = Vec::new();
    for &k in &missing {
        let dir = stage(&work.0, chosen[k]);
        for d in ["heap", "saves"] {
            io(&dir, std::fs::create_dir_all(dir.join(d)))?;
        }
        options.push(Options {
            keep_saves: Some(dir.join("saves")),
            logs: LogDirs {
                stack_audit: (!verdict).then(|| dir.clone()),
                heap_audit: (!verdict).then(|| dir.join("heap")),
                ..LogDirs::default()
            },
            ..base.clone()
        });
    }
    let exe = build.join(check::ON);
    let jobs: Vec<Job> = missing.iter().zip(&options).map(|(&k, o)| Job { exe: &exe, session: chosen[k], options: o, tag: String::new() }).collect();
    let no_log = |s: &Session| !verdict && std::fs::metadata(stage(&work.0, s).join(format!("{}.tsv", s.name))).map_or(true, |m| m.len() == 0);
    // Each session's results are filed as soon as it ends, so that those of a run
    // stopped before its end stay.
    let filing = std::sync::Mutex::new(vec![None; missing.len()]);
    let file_one = |j: usize, r: &Report| {
        let s = chosen[missing[j]];
        if r.error.is_some() || no_log(s) {
            return;
        }
        let dir = stage(&work.0, s);
        let done = finish(s, &dir, r).and_then(|()| match (&cache, &keys[missing[j]]) {
            (Some(cache), Some(key)) => file(cache, key, &dir),
            _ => Ok(()),
        });
        filing.lock().unwrap()[j] = done.err();
    };
    let reports = if jobs.is_empty() { Vec::new() } else { play::all_then(&jobs, base.jobs, file_one) };
    let mut filing = filing.into_inner().unwrap().into_iter();

    let mut failed = false;
    let mut golden = Vec::new();
    let mut reports = reports.into_iter();
    for (k, s) in chosen.iter().enumerate() {
        let n = &s.name;
        let src = if kept[k] { cache.as_ref().unwrap().join(keys[k].as_ref().unwrap()) } else { stage(&work.0, s) };
        if !kept[k] {
            let r = reports.next().unwrap();
            let error = r.error.clone().or_else(|| no_log(s).then(|| format!("{n}: no log"))).or(filing.next().unwrap());
            if let Some(e) = error {
                // What it hashed before it failed is kept, as when it played alone.
                for l in &r.lines {
                    writeln!(golden, "{l}").unwrap();
                }
                eprintln!("{e}");
                failed = true;
                continue;
            }
        }
        let path = src.join("golden.txt");
        golden.extend(io(&path, std::fs::read(&path))?);
        copy_tree(&src.join("saves"), &out.join("saves"))?;
        let note = if kept[k] { " (kept)" } else { "" };
        if verdict {
            println!("{n}: played{note}");
            continue;
        }
        let log = format!("{n}.tsv");
        let text = io(&src.join(&log), std::fs::read(src.join(&log)))?;
        io(out, std::fs::write(out.join(&log), &text))?;
        let heap = src.join("heap").join(&log);
        if heap.is_file() {
            io(&heap, std::fs::copy(&heap, out.join("heap").join(&log)))?;
        }
        let lines = text.split(|b| *b == b'\n').filter(|l| !l.is_empty()).count();
        println!("{n}: {lines} lines{note}");
    }
    let path = out.join("golden.txt");
    io(&path, std::fs::write(&path, &golden))?;
    for l in String::from_utf8_lossy(&golden).lines() {
        println!("golden: {l}");
    }
    if let Some(cache) = cache.as_ref().filter(|_| listed) {
        evict(cache)?;
    }
    Ok(failed)
}
