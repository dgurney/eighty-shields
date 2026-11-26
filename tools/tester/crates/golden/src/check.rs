//! The check that hand-written functions change nothing the golden master sees (docs/
//! ARCHITECTURE.md, "Hand-written functions"): plays each session with and without
//! them, side by side, and compares. Compared are the value hashes, the screen hashes
//! (what the game drew, which a rewrite of the interface must leave the same) and the
//! saves without the bytes the game never set: hand-written code keeps only what
//! matters to the game, not the original's memory.
//!
//! With `by_memory`, the memory hashes and the whole saves are compared too, and a pair
//! whose memory and value hashes disagree fails: the check for a change that should
//! leave memory as it was.
//!
//! With `scribble`, the executable with overrides plays with the call guard on
//! (CIV3R_CALL_SCRIBBLE=1): each call from hand-written code fills the stack below the
//! esp it is made from (civ3/include/civ3/guest/hand_written.h, detail::scribble), so that a
//! hand-written function that keeps a local there through a call plays otherwise. The
//! fill reaches only dead stack, which the compared hashes and saves leave out or never
//! hold (docs/re/stack.md, "What the reads change"). The executable without overrides
//! plays without it, and so do both with `by_memory`, as the memory hashes cover the
//! stack.

use crate::play::{self, Job, Options, Report};
use crate::heavy;
use crate::save;
use crate::sessions::Session;
use std::path::{Path, PathBuf};
use std::process::Command;

/// The two executables of a build tree or of two, and what they were built from.
pub struct Pair {
    pub on: PathBuf,
    pub off: PathBuf,
    pub label_on: String,
    pub label_off: String,
}

pub const ON: &str = "Civ3Remaster";
pub const OFF: &str = "Civ3RemasterWithout";

/// What a CMake cache says of a variable.
pub fn cached(build: &Path, name: &str) -> Option<String> {
    let text = std::fs::read_to_string(build.join("CMakeCache.txt")).ok()?;
    let mark = format!("{name}:");
    text.lines().find(|l| l.starts_with(&mark))?.split_once('=').map(|(_, v)| v.to_owned())
}

/// The pairs that `builds` name: one tree holds both executables, and two are a build
/// with overrides and one without (-DCIV3_OVERRIDES=OFF), which must be of one install
/// and one source tree.
pub fn pairs(builds: &[PathBuf]) -> Result<Vec<Pair>, String> {
    if builds.len() == 1 {
        let b = &builds[0];
        if cached(b, "CIV3_OVERRIDES").as_deref() == Some("OFF") {
            return Err(format!("{} has no overrides: name the build with them too", b.display()));
        }
        return Ok(vec![Pair {
            on: b.join(ON),
            off: b.join(OFF),
            label_on: format!("{}/{ON}", b.display()),
            label_off: format!("{}/{OFF}", b.display()),
        }]);
    }
    if builds.len() % 2 != 0 {
        return Err("name one build tree that holds both executables, or pairs of a build with overrides and one without".to_owned());
    }
    let mut out = Vec::new();
    for b in builds.chunks(2) {
        let (on, off) = (&b[0], &b[1]);
        if cached(on, "CIV3_OVERRIDES").as_deref() == Some("OFF") || cached(off, "CIV3_OVERRIDES").as_deref() != Some("OFF") {
            return Err(format!("{} must have overrides and {} not (-DCIV3_OVERRIDES=OFF)", on.display(), off.display()));
        }
        if cached(on, "CIV3_DIR") != cached(off, "CIV3_DIR") {
            return Err(format!("{} and {} are builds of different installs", on.display(), off.display()));
        }
        // From a worktree, the main checkout's builds would compare other code.
        if cached(on, "CMAKE_HOME_DIRECTORY") != cached(off, "CMAKE_HOME_DIRECTORY") {
            return Err(format!("{} and {} are builds of different source trees", on.display(), off.display()));
        }
        out.push(Pair { on: on.join(ON), off: off.join(ON), label_on: on.display().to_string(), label_off: off.display().to_string() });
    }
    Ok(out)
}

pub fn comparison_pairs(builds: &[PathBuf], oracle: Option<&Path>) -> Result<Vec<Pair>, String> {
    let Some(oracle) = oracle else { return pairs(builds) };
    let [build] = builds else { return Err("--oracle takes one candidate build".into()) };
    let on = build.join(ON);
    let off = oracle.join(ON);
    Ok(vec![Pair { label_on: on.display().to_string(), label_off: off.display().to_string(), on, off }])
}

pub fn build_comparison(builds: &[PathBuf], oracle: Option<&Path>) -> Result<(), String> {
    let Some(oracle) = oracle else { return bring_up_to_date(builds) };
    build_targets(&builds[0], &[ON])?;
    if builds[0] != oracle { build_targets(oracle, &[ON])?; }
    Ok(())
}

pub(crate) fn build_targets(build: &Path, targets: &[&str]) -> Result<(), String> {
    let status = Command::new("ninja")
        .arg("-C").arg(build).arg("-j").arg(heavy::jobs().to_string())
        .args(targets).stdout(std::process::Stdio::null()).status();
    match status {
        Ok(s) if s.success() => Ok(()),
        _ => Err(format!("building {} failed", build.display())),
    }
}

/// Brings the builds up to date: their executables, and nothing else.
pub fn bring_up_to_date(builds: &[PathBuf]) -> Result<(), String> {
    if builds.len() == 1 {
        return build_targets(&builds[0], &[ON, OFF]);
    }
    for b in builds {
        build_targets(b, &[ON])?;
    }
    Ok(())
}

/// The lines of a run that are compared: by value, its memory hashes are not, were they
/// asked for at all.
fn compared(r: &Report, by_memory: bool) -> Vec<&String> {
    r.lines.iter().filter(|l| by_memory || !l.contains(": state hash ")).collect()
}

fn of_kind<'a>(r: &'a Report, kind: &str) -> Vec<&'a String> {
    let mark = format!(": {kind} hash ");
    r.lines.iter().filter(|l| l.contains(&mark)).collect()
}

pub struct Outcome {
    pub failed: bool,
    pub lines: usize,
    /// The verified `on` (with-overrides) reports paired with their session
    /// name, populated so `golden record` can write `tools/tests/golden-hashes.txt`
    /// by name without replaying every session a second time.
    pub on_reports: Vec<(String, Report)>,
}

/// Plays both sides of a pair at once and compares them. Saves are kept in `work` only
/// until they are compared.
pub fn run(pair: &Pair, sessions: &[&Session], base: &Options, by_memory: bool, scribble: bool, keep: Option<&Path>) -> Result<Outcome, String> {
    let saves_in = keep.unwrap_or(&base.work);
    let on_saves = saves_in.join("saves-on");
    let off_saves = saves_in.join("saves-off");
    let options = |saves: &PathBuf, side: &str, scribble: bool| Options {
        keep_saves: Some(saves.clone()),
        unset: !by_memory,
        memory: by_memory,
        scribble: Some(scribble),
        logs: base.logs.child(side),
        ..base.clone()
    };
    let (on_options, off_options) = (options(&on_saves, "on", scribble), options(&off_saves, "off", false));
    crate::make_dirs(&on_options.logs);
    crate::make_dirs(&off_options.logs);
    let mut jobs = Vec::new();
    // Each session's two plays next to each other, so that a pair ends about together
    // and the saves it leaves don't wait for long.
    for s in sessions {
        jobs.push(Job { exe: &pair.on, session: s, options: &on_options, tag: "on-".to_owned() });
        jobs.push(Job { exe: &pair.off, session: s, options: &off_options, tag: "off-".to_owned() });
    }
    let reports = play::all(&jobs, base.jobs);
    if let Some(keep) = keep {
        for (name, side) in [("on.txt", 0), ("off.txt", 1)] {
            let text: Vec<&str> = reports.iter().skip(side).step_by(2).flat_map(|r| r.lines.iter().map(String::as_str)).collect();
            let path = keep.join(name);
            std::fs::write(&path, text.join("\n") + "\n").map_err(|e| format!("{}: {e}", path.display()))?;
        }
    }
    let mut failed = false;
    let mut lines = 0;
    let mut memory_differs = false;
    for (k, s) in sessions.iter().enumerate() {
        let (on, off) = (&reports[2 * k], &reports[2 * k + 1]);
        for (r, label) in [(on, &pair.label_on), (off, &pair.label_off)] {
            if let Some(e) = &r.error {
                eprintln!("{label}: {e}");
                failed = true;
            }
        }
        if on.error.is_some() || off.error.is_some() {
            continue;
        }
        if by_memory {
            let memory_same = of_kind(on, "state") == of_kind(off, "state");
            let value_same = of_kind(on, "value") == of_kind(off, "value");
            if memory_same != value_same {
                eprintln!("{} and {}: the memory and value hashes of {} disagree", pair.label_on, pair.label_off, s.name);
                failed = true;
            }
        } else if of_kind(on, "state") != of_kind(off, "state") {
            memory_differs = true;
        }
        let (a, b) = (compared(off, by_memory), compared(on, by_memory));
        lines += b.len();
        if a != b {
            failed = true;
            println!("{}: {} and {} differ:", s.name, pair.label_off, pair.label_on);
            for l in &a {
                if !b.contains(l) {
                    println!("-{l}");
                }
            }
            for l in &b {
                if !a.contains(l) {
                    println!("+{l}");
                }
            }
            show_saves(s, &off_saves, &on_saves);
        }
    }
    if memory_differs {
        println!("{} and {}: the memory hashes differ (not compared)", pair.label_on, pair.label_off);
    }
    if !failed {
        println!("{} and {}: same hashes and saves ({lines} lines)", pair.label_on, pair.label_off);
    }
    let on_reports = sessions
        .iter()
        .zip(reports.into_iter().step_by(2))
        .map(|(s, r)| (s.name.clone(), r))
        .collect();
    Ok(Outcome { failed, lines, on_reports })
}

fn show_saves(s: &Session, off: &Path, on: &Path) {
    let mut names = if s.autosaves == 1 {
        vec![format!("{}.SAV", s.name)]
    } else {
        (0..s.autosaves).map(|k| format!("{}-{k}.SAV", s.name)).collect()
    };
    if s.saved == 1 {
        names.push(format!("{}-saved.SAV", s.name));
    } else {
        names.extend((0..s.saved).map(|k| format!("{}-saved-{k}.SAV", s.name)));
    }
    for n in names {
        let (a, b) = (off.join(&n), on.join(&n));
        if std::fs::read(&a).ok() != std::fs::read(&b).ok() {
            println!("{n} differs:");
            if let Err(e) = save::diff(&a, &b, false, false) {
                eprintln!("{e}");
            }
        }
    }
}
