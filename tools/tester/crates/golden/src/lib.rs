//! The golden master harness and tools around saved games and a running game:
//! `civ3-golden`.

pub mod check;
#[cfg(unix)]
mod gate;
#[cfg(unix)]
pub mod control;
pub mod heavy;
pub mod key;
#[cfg(unix)]
pub mod mp;
pub mod panics;
pub mod play;
#[cfg(unix)]
pub mod receipt;
pub mod roundtrip;
#[cfg(unix)]
pub mod reuse;
pub mod save;
pub mod seeds;
pub mod sessions;
mod slots;
pub mod usage;
#[cfg(unix)]
pub mod verify;

use play::{Job, LogDirs, Options};
use std::path::{Path, PathBuf};

pub const USAGE: &str = "usage: <tool> golden [--watch[=<session>,...]] [--sessions=<session>,...] [--memory] [--unset] [build dir [save dir]]
           golden list
           golden check [--oracle=<build>] [--by-memory] [--sessions=<session>,...] [--no-build] [--keep=<dir>] [<build> | <candidate> <reference>...]
           golden seeds [--seeds=<n>] [--first=<k>] <candidate> <reference>...
           golden mp [--sessions=<session>,...] [--game=<game>:<executable>]... [--keep=<dir>] [build dir]
           golden mp check [--oracle=<build>] [--sessions=<session>,...] [--no-build] [<build> | <candidate> <reference>]
           golden mp list
           golden record [--oracle=<build>] [--no-build] [build dir]
           golden verify [--sp-only [--first-failure] | --mp-only] [--sessions=[sp/|mp/]<session>,...] [--passed=<file>] [--no-build] [build dir]
           golden roundtrip [--saves=<save>,...] [--passed=<file>] [--no-build] [--keep=<dir>] [-v] [build dir]
           golden gate [--no-build] [--full] [--fresh] [<GCC build dir> <Clang build dir>]
           golden lock [--writes <dir>]... <what> -- <command>...
           golden lock --status
           golden slot --slots=all -- <command>...
           golden stop [--now]
           golden resume
       <tool> savediff [-v] [--unset] a.SAV b.SAV
       <tool> savediff --hash [--unset] a.SAV
       <tool> savedebug [--off] save.SAV
       <tool> control [-s SOCKET] [-t SECONDS] [step...]";

pub fn repo_root() -> PathBuf {
    match std::env::var_os("CIV3_REPO") {
        Some(r) => r.into(),
        None => Path::new(env!("CARGO_MANIFEST_DIR")).ancestors().nth(4).unwrap().to_owned(),
    }
}

fn die(msg: &str) -> ! {
    eprintln!("{msg}");
    std::process::exit(2)
}

/// A directory for overlays that goes away when the run does.
struct Work(PathBuf);

impl Work {
    fn new() -> Work {
        let base = std::env::var_os("CIV3R_GOLDEN_WORK").map_or_else(std::env::temp_dir, PathBuf::from);
        let dir = base.join(format!("civ3-golden-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap_or_else(|e| die(&format!("{}: {e}", dir.display())));
        heavy::remove_if_ended(&dir);
        Work(dir)
    }
}

impl Drop for Work {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

fn base_options(repo: &Path, work: &Path) -> Options {
    Options {
        repo: repo.to_owned(),
        game: std::env::var_os("CIV3_DIR").map_or_else(|| repo.join("game_gog"), PathBuf::from),
        work: work.to_owned(),
        logs: LogDirs::from_env(),
        jobs: heavy::jobs(),
        ..Options::default()
    }
}

fn absolute(p: &str) -> PathBuf {
    std::path::absolute(p).unwrap_or_else(|e| die(&format!("{p}: {e}")))
}

fn make_dirs(logs: &LogDirs) {
    for d in [&logs.coverage, &logs.value_dump, &logs.value_coverage].into_iter().flatten() {
        std::fs::create_dir_all(d).unwrap_or_else(|e| die(&format!("{}: {e}", d.display())));
    }
}

fn selected<'a>(all: &'a [sessions::Session], only: &Option<Vec<String>>) -> Vec<&'a sessions::Session> {
    if let Some(names) = only {
        for n in names {
            if !all.iter().any(|s| &s.name == n) {
                die(&format!("no session {n}"));
            }
        }
    }
    all.iter().filter(|s| only.as_ref().is_none_or(|names| names.contains(&s.name))).collect()
}

fn names_of(v: &str) -> Vec<String> {
    let names: Vec<_> = v.split(',').filter(|n| !n.is_empty()).map(str::to_owned).collect();
    if names.is_empty() {
        die("expected at least one name in the filter");
    }
    names
}

fn play_cmd(argv: &[String]) -> i32 {
    let repo = repo_root();
    let mut only = None;
    let (mut watch, mut memory, mut unset) = (None, false, std::env::var("GOLDEN_UNSET").is_ok_and(|v| v == "ignore"));
    let mut positional = Vec::new();
    for a in argv {
        match a.as_str() {
            "--watch" => watch = Some(None),
            "--memory" => memory = true,
            "--unset" => unset = true,
            _ => {
                if let Some(v) = a.strip_prefix("--watch=") {
                    watch = Some(Some(names_of(v)));
                } else if let Some(v) = a.strip_prefix("--sessions=") {
                    only = Some(names_of(v));
                } else if a.starts_with("--") {
                    die(USAGE);
                } else {
                    positional.push(a.clone());
                }
            }
        }
    }
    let all = sessions::load(&repo).unwrap_or_else(|e| die(&e));
    let build = absolute(positional.first().map_or("build", |s| s));
    let saves = positional.get(1).map(|p| absolute(p));
    let lock = heavy::acquire(&format!("golden {}", argv.join(" ")), &saves.iter().map(PathBuf::as_path).collect::<Vec<_>>());
    let work = Work::new();
    let mut o = base_options(&repo, &work.0);
    o.memory = memory;
    o.unset = unset;
    o.watch = watch.is_some();
    o.keep_saves = saves;
    if o.watch {
        o.jobs = 1;
        if let Some(Some(names)) = &watch {
            only = Some(names.clone());
        }
    }
    make_dirs(&o.logs);
    let chosen = selected(&all, &only);
    let exe = build.join(check::ON);
    let jobs: Vec<Job> = chosen.iter().map(|s| Job { exe: &exe, session: s, options: &o, tag: String::new() }).collect();
    let reports = play::all(&jobs, o.jobs);
    let mut failed = false;
    for r in &reports {
        for l in &r.lines {
            println!("{l}");
        }
        if let Some(e) = &r.error {
            eprintln!("{e}");
            failed = true;
        }
    }
    heavy::release(lock);
    i32::from(failed)
}

fn builds_of(args: &[String]) -> Vec<PathBuf> {
    if args.is_empty() { vec![absolute("build")] } else { args.iter().map(|b| absolute(b)).collect() }
}

/// Compares pairs of builds side by side on the golden master's sessions.
pub fn check_builds(builds: &[PathBuf], only: &Option<Vec<String>>, by_memory: bool, keep: Option<&Path>, repo: &Path) -> Result<bool, String> {
    run_pairs(&check::pairs(builds)?, only, by_memory, keep, repo)
}

fn run_pairs(pairs: &[check::Pair], only: &Option<Vec<String>>, by_memory: bool, keep: Option<&Path>, repo: &Path) -> Result<bool, String> {
    let all = sessions::load(repo)?;
    let work = Work::new();
    let mut failed = false;
    for (k, pair) in pairs.iter().enumerate() {
        let mut o = base_options(repo, &work.0.join(k.to_string()));
        std::fs::create_dir_all(&o.work).map_err(|e| e.to_string())?;
        // Each build plays the install it was configured with.
        if let Some(g) = check::cached(pair.on.parent().unwrap(), "CIV3_DIR") {
            o.game = g.into();
        }
        make_dirs(&o.logs);
        // A pair's own folder when there are more than one.
        let kept = keep.map(|d| if pairs.len() == 1 { d.to_owned() } else { d.join(k.to_string()) });
        if let Some(k) = &kept {
            std::fs::create_dir_all(k).map_err(|e| format!("{}: {e}", k.display()))?;
        }
        let outcome = check::run(pair, &selected(&all, only), &o, by_memory, kept.as_deref())?;
        failed |= outcome.failed;
    }
    Ok(!failed)
}

fn check_cmd(argv: &[String]) -> i32 {
    let (mut by_memory, mut build_first) = (false, true);
    let mut only = None;
    let mut oracle = None;
    let mut keep = None;
    let mut positional = Vec::new();
    for a in argv {
        match a.as_str() {
            "--by-memory" => by_memory = true,
            "--no-build" => build_first = false,
            _ => {
                if let Some(v) = a.strip_prefix("--oracle=") {
                    oracle = Some(absolute(v));
                } else if let Some(v) = a.strip_prefix("--sessions=") {
                    only = Some(names_of(v));
                } else if let Some(v) = a.strip_prefix("--keep=") {
                    keep = Some(absolute(v));
                } else if a.starts_with("--") {
                    die(USAGE);
                } else {
                    positional.push(a.clone());
                }
            }
        }
    }
    let builds = builds_of(&positional);
    let pairs = check::comparison_pairs(&builds, oracle.as_deref()).unwrap_or_else(|e| die(&e));
    let mut writes: Vec<&Path> = builds.iter().map(PathBuf::as_path).collect();
    writes.extend(oracle.as_deref());
    writes.extend(keep.as_deref());
    let lock = heavy::acquire(&format!("golden check {}", argv.join(" ")), &writes);
    let start = std::time::Instant::now();
    let result = (if build_first { check::build_comparison(&builds, oracle.as_deref()) } else { Ok(()) }).and_then(|()| run_pairs(&pairs, &only, by_memory, keep.as_deref(), &repo_root()));
    heavy::release(lock);
    eprintln!("ran in {:.1}s", start.elapsed().as_secs_f64());
    match result {
        Ok(same) => i32::from(!same),
        Err(e) => die(&e),
    }
}

/// `golden mp check` on an already-loaded session list (used by `golden record`
/// so session definitions are snapshotted before playback), returning whether
/// all sessions matched and a map from session name to its verified candidate lines.
#[cfg(unix)]
pub(crate) fn mp_check_sessions(
    build: &Path,
    oracle: &Path,
    chosen: &[&mp::Session],
    repo: &Path,
) -> Result<(bool, std::collections::BTreeMap<String, Vec<String>>), String> {
    let work = Work::new();
    let mut o = base_options(repo, &work.0);
    if let Some(g) = check::cached(build, "CIV3_DIR") {
        o.game = g.into();
    }
    let on = build.join(check::ON);
    let off = oracle.join(check::ON);
    let mut plays = Vec::new();
    for s in chosen {
        for (tag, exes) in mp::variants(&on, &off, s.games) {
            plays.push(mp::Play { session: s, exes, paired: true, tag: tag.to_owned() });
        }
    }
    let results = mp::play_all(&plays, &o, o.jobs);
    let mut same = true;
    let mut recorded = std::collections::BTreeMap::new();
    for (k, s) in chosen.iter().enumerate() {
        let three = &results[3 * k..3 * k + 3];
        let mut first: Option<Vec<String>> = None;
        for (p, r) in plays[3 * k..3 * k + 3].iter().zip(three) {
            match r {
                Err(e) => {
                    eprintln!("{} ({}): {e}", s.name, p.tag);
                    same = false;
                }
                Ok(reports) => {
                    for e in reports.iter().filter_map(|r| r.error.as_ref()) {
                        eprintln!("{} ({}): {e}", s.name, p.tag);
                        same = false;
                    }
                    let lines = mp::lines(reports);
                    match &first {
                        None => {
                            for l in &lines {
                                println!("{l}");
                            }
                            first = Some(lines);
                        }
                        Some(f) if *f != lines => {
                            same = false;
                            eprintln!("{}: {} differs from {}:", s.name, p.tag, plays[3 * k].tag);
                            // Line by line, as golden check compares: the hashes come in
                            // the order the session takes them.
                            for i in 0..lines.len().max(f.len()) {
                                let (x, y) = (f.get(i), lines.get(i));
                                if x != y {
                                    eprintln!("  {}: {}", plays[3 * k].tag, x.map_or("(none)", |s| s.as_str()));
                                    eprintln!("  {}: {}", p.tag, y.map_or("(none)", |s| s.as_str()));
                                }
                            }
                        }
                        Some(_) => {}
                    }
                }
            }
        }
        if three.iter().all(Result::is_ok) {
            println!("{}: candidate, oracle and mixed played", s.name);
        } else {
            println!("{}: FAILED", s.name);
        }
        if let Some(lines) = first {
            recorded.insert(s.name.clone(), lines);
        }
    }
    Ok((same, recorded))
}

#[cfg(unix)]
fn mp_check_builds(build: &Path, oracle: &Path, only: &Option<Vec<String>>, repo: &Path) -> Result<bool, String> {
    let all = mp::load(repo)?;
    let chosen: Vec<&mp::Session> = all.iter().filter(|s| only.as_ref().is_none_or(|n| n.contains(&s.name))).collect();
    if let Some(names) = only {
        for n in names {
            if !all.iter().any(|s| &s.name == n) {
                return Err(format!("no multiplayer session {n}"));
            }
        }
    }
    Ok(mp_check_sessions(build, oracle, &chosen, repo)?.0)
}

#[cfg(unix)]
fn mp_cmd(argv: &[String]) -> i32 {
    let repo = repo_root();
    if argv.first().map(String::as_str) == Some("list") {
        for s in mp::load(&repo).unwrap_or_else(|e| die(&e)) {
            let args: Vec<String> = s.args.iter().map(|(k, v)| format!("{k}={v}")).collect();
            println!("{}\t{}", s.name, args.join("\t"));
        }
        return 0;
    }
    let checking = argv.first().map(String::as_str) == Some("check");
    let argv = if checking { &argv[1..] } else { argv };
    let mut build_first = true;
    let (mut only, mut keep) = (None, None);
    let mut oracle = None;
    let mut swaps: Vec<(char, PathBuf)> = Vec::new();
    let mut positional = Vec::new();
    for a in argv {
        match a.as_str() {
            "--no-build" => build_first = false,
            _ => {
                if let Some(v) = a.strip_prefix("--oracle=") {
                    if !checking { die(USAGE); }
                    oracle = Some(absolute(v));
                } else if let Some(v) = a.strip_prefix("--sessions=") {
                    only = Some(names_of(v));
                } else if let Some(v) = a.strip_prefix("--keep=") {
                    keep = Some(absolute(v));
                } else if let Some(v) = a.strip_prefix("--game=") {
                    let (g, exe) = v.split_once(':').unwrap_or_else(|| die(USAGE));
                    let mut cs = g.chars();
                    let (Some(c), None) = (cs.next(), cs.next()) else { die(USAGE) };
                    swaps.push((c, absolute(exe)));
                } else if a.starts_with("--") {
                    die(USAGE);
                } else {
                    positional.push(a.clone());
                }
            }
        }
    }
    let (build, oracle) = if checking {
        match (oracle, positional.as_slice()) {
            (Some(o), []) => (absolute("build"), Some(o)),
            (Some(o), [b]) => (absolute(b), Some(o)),
            (None, [b, o]) => (absolute(b), Some(absolute(o))),
            _ => die("golden mp check requires --oracle=<build> [build] or <candidate> <reference>"),
        }
    } else {
        if positional.len() > 1 { die(USAGE); }
        (absolute(positional.first().map_or("build", |s| s)), None)
    };
    let mut writes = vec![build.as_path()];
    writes.extend(oracle.as_deref());
    writes.extend(keep.as_deref());
    let lock = heavy::acquire(&format!("golden mp {}", argv.join(" ")), &writes);
    let start = std::time::Instant::now();
    let code = if checking {
        let oracle = oracle.as_deref().unwrap();
        let result = (if build_first { check::build_comparison(std::slice::from_ref(&build), Some(oracle)) } else { Ok(()) })
            .and_then(|()| mp_check_builds(&build, oracle, &only, &repo));
        match result {
            Ok(same) => i32::from(!same),
            Err(e) => die(&e),
        }
    } else {
        let all = mp::load(&repo).unwrap_or_else(|e| die(&e));
        let chosen: Vec<&mp::Session> = all.iter().filter(|s| only.as_ref().is_none_or(|n| n.contains(&s.name))).collect();
        let work = Work::new();
        let mut o = base_options(&repo, &work.0);
        if let Some(g) = check::cached(&build, "CIV3_DIR") {
            o.game = g.into();
        }
        o.keep_saves = keep.clone();
        if let Some(k) = &keep {
            o.work = k.clone();
        }
        make_dirs(&o.logs);
        let plays: Vec<mp::Play> = chosen
            .iter()
            .map(|s| {
                let mut exes = vec![build.join(check::ON); s.games];
                for (c, exe) in &swaps {
                    let g = (*c as usize).wrapping_sub('a' as usize);
                    if g < s.games {
                        exes[g] = exe.clone();
                    }
                }
                mp::Play { session: s, exes, paired: false, tag: String::new() }
            })
            .collect();
        let mut failed = false;
        for (p, r) in plays.iter().zip(mp::play_all(&plays, &o, o.jobs)) {
            match r {
                Err(e) => {
                    eprintln!("{}: {e}", p.session.name);
                    failed = true;
                }
                Ok(reports) => {
                    for l in mp::lines(&reports) {
                        println!("{l}");
                    }
                    for e in reports.iter().filter_map(|r| r.error.as_ref()) {
                        eprintln!("{e}");
                        failed = true;
                    }
                }
            }
        }
        i32::from(failed)
    };
    heavy::release(lock);
    eprintln!("ran in {:.1}s", start.elapsed().as_secs_f64());
    code
}

fn seeds_cmd(argv: &[String]) -> i32 {
    let (mut seeds, mut first) = (60, 1);
    let mut positional = Vec::new();
    for a in argv {
        if let Some(v) = a.strip_prefix("--seeds=") {
            seeds = v.parse().unwrap_or_else(|_| die(USAGE));
        } else if let Some(v) = a.strip_prefix("--first=") {
            first = v.parse().unwrap_or_else(|_| die(USAGE));
        } else if a.starts_with("--") {
            die(USAGE);
        } else {
            positional.push(a.clone());
        }
    }
    let builds = builds_of(&positional);
    let pairs = check::pairs(&builds).unwrap_or_else(|e| die(&e));
    let lock = heavy::acquire(&format!("golden seeds {}", argv.join(" ")), &[]);
    let repo = repo_root();
    let work = Work::new();
    let o = base_options(&repo, &work.0);
    let same = pairs.iter().map(|p| seeds::run(p, first, seeds, &o)).fold(true, |a, b| a && b);
    heavy::release(lock);
    i32::from(!same)
}

/// Runs the command under the lock. It takes the lock and stays as the command's
/// parent, for the watchdog; where an ancestor has the lock already it becomes the
/// command. Either way CIV3R_HEAVY_PID names this process: a script that sources
/// tools/tests/heavy.sh knows by its parent's pid or its own that it runs under the
/// lock now.
fn lock_cmd(argv: &[String]) -> i32 {
    use std::os::unix::process::CommandExt;
    if let [a] = argv {
        if a == "--status" {
            let all = heavy::entries();
            if let Some(who) = heavy::draining() {
                println!("draining: `golden stop` was asked by {who}");
            }
            if all.is_empty() {
                println!("nothing holds or waits for the heavy lock");
            }
            for e in all {
                println!("{}", e.line());
            }
            return 0;
        }
    }
    let Some(split) = argv.iter().position(|a| a == "--") else { die(USAGE) };
    let [cmd, args @ ..] = &argv[split + 1..] else { die(USAGE) };
    let (mut writes, mut what) = (Vec::new(), &argv[..split]);
    while let [flag, dir, rest @ ..] = what {
        if flag != "--writes" {
            break;
        }
        writes.push(absolute(dir));
        what = rest;
    }
    let fd = heavy::acquire(&what.join(" "), &writes.iter().map(PathBuf::as_path).collect::<Vec<_>>());
    let mut command = std::process::Command::new(cmd);
    command.args(args);
    if fd >= 0 {
        return heavy::hold_while(fd, &mut command);
    }
    let error = command.env("CIV3R_HEAVY_PID", std::process::id().to_string()).exec();
    die(&format!("{cmd}: {error}"))
}

fn slot_cmd(argv: &[String]) -> i32 {
    use std::os::unix::process::CommandExt;
    let [all, separator, cmd, args @ ..] = argv else { die(USAGE) };
    if all != "--slots=all" || separator != "--" { die(USAGE); }
    let slots = slots::Slots::acquire(0).unwrap_or_else(|e| {
        heavy::stop_if_draining("waiting for slots");
        die(&e);
    });
    let mut command = std::process::Command::new(cmd);
    command.args(args);
    slots.inherit(&mut command, false);
    let error = command.exec();
    die(&format!("{cmd}: {error}"))
}

fn stop_cmd(argv: &[String]) -> i32 {
    match argv {
        [] => heavy::stop(false),
        [a] if a == "--now" => heavy::stop(true),
        _ => die(USAGE),
    }
}

/// Writes what passed, a line each, for `golden gate`, which keeps them for reuse.
fn write_passed(path: Option<&Path>, passed: &[String]) {
    if let Some(path) = path {
        let text: String = passed.iter().map(|p| format!("{p}\n")).collect();
        std::fs::write(path, text).unwrap_or_else(|e| die(&format!("{}: {e}", path.display())));
    }
}

#[cfg(unix)]
fn verify_selected(build: &Path, sp_only: bool, mp_only: bool, only: &Option<Vec<String>>, repo: &Path, first_failure: bool) -> Result<verify::Verdict, String> {
    let work = Work::new();
    let mut o = base_options(repo, &work.0);
    if let Some(g) = check::cached(build, "CIV3_DIR") {
        o.game = g.into();
    }
    verify::verify(build, sp_only, mp_only, only, &o, first_failure)
}

#[cfg(unix)]
fn verify_cmd(argv: &[String]) -> i32 {
    let (mut build_first, mut sp_only, mut mp_only) = (true, false, false);
    let mut first_failure = false;
    let (mut only, mut passed) = (None, None);
    let mut positional = Vec::new();
    for a in argv {
        match a.as_str() {
            "--no-build" => build_first = false,
            "--sp-only" => sp_only = true,
            "--mp-only" => mp_only = true,
            "--first-failure" => first_failure = true,
            _ => {
                if let Some(v) = a.strip_prefix("--sessions=") {
                    only = Some(names_of(v));
                } else if let Some(v) = a.strip_prefix("--passed=") {
                    passed = Some(absolute(v));
                } else if a.starts_with("--") {
                    die(USAGE);
                } else {
                    positional.push(a.clone());
                }
            }
        }
    }
    if sp_only && mp_only {
        die("--sp-only and --mp-only cannot be used together");
    }
    if first_failure && !sp_only {
        die("--first-failure requires --sp-only");
    }
    let repo = repo_root();
    if let Err(e) = verify::preflight(&repo, sp_only, mp_only, &only) {
        die(&e);
    }
    let build = absolute(positional.first().map_or("build", |s| s));
    let lock = heavy::acquire(&format!("golden verify {}", argv.join(" ")), &[build.as_path()]);
    let start = std::time::Instant::now();
    let result = (if build_first {
        check::build_targets(&build, &[check::ON])
    } else {
        Ok(())
    })
    .and_then(|()| verify_selected(&build, sp_only, mp_only, &only, &repo, first_failure));
    heavy::release(lock);
    eprintln!("ran in {:.1}s", start.elapsed().as_secs_f64());
    match result {
        Ok(v) => {
            write_passed(passed.as_deref(), &v.passed);
            i32::from(v.failed > 0)
        }
        Err(e) => die(&e),
    }
}

#[cfg(unix)]
fn record_cmd(argv: &[String]) -> i32 {
    let mut build_first = true;
    let mut oracle = None;
    let mut positional = Vec::new();
    for a in argv {
        match a.as_str() {
            "--no-build" => build_first = false,
            _ => {
                if let Some(v) = a.strip_prefix("--oracle=") {
                    oracle = Some(absolute(v));
                } else if a.starts_with("--") {
                    die(USAGE);
                } else {
                    positional.push(a.clone());
                }
            }
        }
    }
    if positional.len() > 1 {
        die(USAGE);
    }
    let build = absolute(positional.first().map_or("build", |s| s));
    let repo = repo_root();
    let mut writes = vec![build.as_path(), repo.as_path()];
    writes.extend(oracle.as_deref());
    let lock = heavy::acquire(&format!("golden record {}", argv.join(" ")), &writes);
    let start = std::time::Instant::now();
    let result = (if build_first {
        if let Some(o) = oracle.as_deref() {
            check::build_comparison(std::slice::from_ref(&build), Some(o))
        } else {
            check::build_targets(&build, &[check::ON])
        }
    } else {
        Ok(())
    })
    .and_then(|()| {
        let work = Work::new();
        let mut o = base_options(&repo, &work.0);
        if let Some(g) = check::cached(&build, "CIV3_DIR") {
            o.game = g.into();
        }
        verify::record(&build, oracle.as_deref(), &o)
    });
    heavy::release(lock);
    eprintln!("ran in {:.1}s", start.elapsed().as_secs_f64());
    match result {
        Ok(()) => 0,
        Err(e) => die(&e),
    }
}

fn roundtrip_build(build: &Path, only: &Option<Vec<String>>, keep: Option<&Path>, verbose: bool, repo: &Path) -> Result<(bool, Vec<String>), String> {
    let work = Work::new();
    let mut o = base_options(repo, &work.0);
    if let Some(g) = check::cached(build, "CIV3_DIR") {
        o.game = g.into();
    }
    roundtrip::run(build, only, keep, verbose, &o)
}

fn roundtrip_cmd(argv: &[String]) -> i32 {
    let (mut build_first, mut verbose) = (true, false);
    let (mut only, mut keep, mut passed) = (None, None, None);
    let mut positional = Vec::new();
    for a in argv {
        match a.as_str() {
            "--no-build" => build_first = false,
            "-v" | "--verbose" => verbose = true,
            _ => {
                if let Some(v) = a.strip_prefix("--saves=") {
                    only = Some(names_of(v));
                } else if let Some(v) = a.strip_prefix("--passed=") {
                    passed = Some(absolute(v));
                } else if let Some(v) = a.strip_prefix("--keep=") {
                    keep = Some(absolute(v));
                } else if a.starts_with("--") {
                    die(USAGE);
                } else {
                    positional.push(a.clone());
                }
            }
        }
    }
    let build = absolute(positional.first().map_or("build", |s| s));
    let mut writes = vec![build.as_path()];
    writes.extend(keep.as_deref());
    let lock = heavy::acquire(&format!("golden roundtrip {}", argv.join(" ")), &writes);
    let start = std::time::Instant::now();
    let result = (if build_first {
        check::build_targets(&build, &[check::ON])
    } else {
        Ok(())
    })
    .and_then(|()| roundtrip_build(&build, &only, keep.as_deref(), verbose, &repo_root()));
    heavy::release(lock);
    eprintln!("ran in {:.1}s", start.elapsed().as_secs_f64());
    match result {
        Ok((ok, saves)) => {
            write_passed(passed.as_deref(), &saves);
            i32::from(!ok)
        }
        Err(e) => die(&e),
    }
}

fn golden(argv: &[String]) -> i32 {
    match argv.first().map(String::as_str) {
        Some("list") => {
            if argv.len() != 1 {
                die(USAGE);
            }
            for s in sessions::load(&repo_root()).unwrap_or_else(|e| die(&e)) {
                println!("{}", s.list_line());
            }
            0
        }
        Some("check") => check_cmd(&argv[1..]),
        Some("seeds") => seeds_cmd(&argv[1..]),
        #[cfg(unix)]
        Some("mp") => mp_cmd(&argv[1..]),
        #[cfg(unix)]
        Some("record") => record_cmd(&argv[1..]),
        #[cfg(unix)]
        Some("verify") => verify_cmd(&argv[1..]),
        Some("roundtrip") => roundtrip_cmd(&argv[1..]),
        #[cfg(unix)]
        Some("gate") => gate::command(&argv[1..]),
        Some("lock") => lock_cmd(&argv[1..]),
        Some("slot") => slot_cmd(&argv[1..]),
        Some("stop") => stop_cmd(&argv[1..]),
        Some("resume") if argv.len() == 1 => heavy::resume(),
        _ => play_cmd(argv),
    }
}

fn savediff(argv: &[String]) -> i32 {
    let (mut verbose, mut unset, mut hash) = (false, false, false);
    let mut files = Vec::new();
    for a in argv {
        match a.as_str() {
            "-v" | "--verbose" => verbose = true,
            "--unset" => unset = true,
            "--hash" => hash = true,
            _ => files.push(PathBuf::from(a)),
        }
    }
    let result = match (hash, files.as_slice()) {
        (true, [a]) => save::hash(a, unset).map(|h| {
            println!("{h}");
            0
        }),
        (false, [a, b]) => save::diff(a, b, verbose, unset),
        _ => die(USAGE),
    };
    result.unwrap_or_else(|e| die(&e))
}

fn savedebug(argv: &[String]) -> i32 {
    let (off, path) = match argv {
        [p] => (false, p),
        [o, p] if o == "--off" => (true, p),
        _ => die(USAGE),
    };
    match save::set_debug(Path::new(path), off) {
        Ok(()) => 0,
        Err(e) => die(&e),
    }
}

/// The commands of the tool, or None for one that isn't: what comes first in `argv`
/// names them.
pub fn command(argv: &[String]) -> Option<i32> {
    let rest = argv.get(1..).unwrap_or(&[]);
    match argv.first().map(String::as_str)? {
        "golden" => Some(golden(rest)),
        "stop" => Some(stop_cmd(rest)),
        "resume" if rest.is_empty() => Some(heavy::resume()),
        "savediff" => Some(savediff(rest)),
        "savedebug" => Some(savedebug(rest)),
        #[cfg(unix)]
        "control" => Some(control::main(rest)),
        _ => None,
    }
}

pub fn cli() {
    panics::exit_on_panic();
    let argv: Vec<String> = std::env::args().skip(1).collect();
    match command(&argv) {
        Some(code) => std::process::exit(code),
        None => {
            eprintln!("{}", USAGE);
            std::process::exit(2)
        }
    }
}
