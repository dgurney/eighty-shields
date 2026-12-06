//! Compares two builds side by side on the golden master's sessions: value hashes,
//! screen hashes, and saves without unset bytes.

use crate::heavy;
use crate::play::{self, Job, Options, Report};
use crate::save;
use crate::sessions::Session;
use std::path::{Path, PathBuf};
use std::process::Command;

/// Two executables to compare side by side.
pub struct Pair {
    pub on: PathBuf,
    pub off: PathBuf,
    pub label_on: String,
    pub label_off: String,
}

pub const ON: &str = "Civ3Remaster";

/// A build to play: its executable, and the checkout and cargo target directory
/// that build it where it is a checkout's own.
#[derive(Clone, Debug, PartialEq)]
pub struct Build {
    pub exe: PathBuf,
    from: Option<(PathBuf, PathBuf)>,
}

impl Build {
    /// What `arg` names: an executable, a directory that holds one, or a cargo
    /// target directory, whose release build it is. A target directory beside a
    /// checkout's Cargo.toml is that checkout's, which builds it; any other build is
    /// played as it is, whatever it was built from.
    pub fn of(arg: &Path) -> Build {
        if arg.is_file() {
            return Build { exe: arg.to_owned(), from: None };
        }
        let (target, exe) = if arg.join(ON).is_file() {
            match arg.parent() {
                Some(target) if arg.file_name().is_some_and(|n| n == "release") => (target.to_owned(), arg.join(ON)),
                _ => return Build { exe: arg.join(ON), from: None },
            }
        } else {
            (arg.to_owned(), arg.join("release").join(ON))
        };
        let checkout = target.parent().filter(|c| c.join("Cargo.toml").is_file() && c.join("platform/main/Cargo.toml").is_file());
        let from = checkout.map(|c| (c.to_owned(), target.clone()));
        Build { exe, from }
    }

    /// Builds the executable where a checkout builds it.
    pub fn bring_up_to_date(&self) -> Result<(), String> {
        let Some((checkout, target)) = &self.from else { return Ok(()) };
        let status = cargo_build(checkout, target, "civ3-main").stdout(std::process::Stdio::null()).status();
        match status {
            Ok(s) if s.success() => Ok(()),
            _ => Err(format!("building {} in {} failed", checkout.display(), target.display())),
        }
    }
}

/// `cargo build` of a package of `checkout` in `target` as the golden master plays
/// it: the release profile and the checkout's lock file and cargo configuration.
pub fn cargo_build(checkout: &Path, target: &Path, package: &str) -> Command {
    let mut cmd = Command::new("cargo");
    cmd.current_dir(checkout)
        .args(["build", "--release", "--locked", "-p", package, "--target-dir"])
        .arg(target)
        .arg("-j")
        .arg(heavy::jobs().to_string());
    cmd
}

/// Pairs of builds to compare side by side (`<candidate> <reference>...`).
pub fn pairs(builds: &[Build]) -> Result<Vec<Pair>, String> {
    if builds.len() < 2 || builds.len() % 2 != 0 {
        return Err("name pairs of builds to compare (or pass --oracle=<build> <build>)".to_owned());
    }
    Ok(builds.chunks(2).map(|b| Pair::of(&b[0].exe, &b[1].exe)).collect())
}

impl Pair {
    pub fn of(on: &Path, off: &Path) -> Pair {
        Pair { on: on.to_owned(), off: off.to_owned(), label_on: on.display().to_string(), label_off: off.display().to_string() }
    }
}

pub fn comparison_pairs(builds: &[Build], oracle: Option<&Build>) -> Result<Vec<Pair>, String> {
    let Some(oracle) = oracle else { return pairs(builds) };
    let [build] = builds else { return Err("--oracle takes one candidate build".into()) };
    Ok(vec![Pair::of(&build.exe, &oracle.exe)])
}

/// Brings the builds' executables up to date, the oracle's too.
pub fn bring_up_to_date(builds: &[Build], oracle: Option<&Build>) -> Result<(), String> {
    for b in builds.iter().chain(oracle.filter(|o| !builds.contains(o))) {
        b.bring_up_to_date()?;
    }
    Ok(())
}

pub struct Outcome {
    pub failed: bool,
    pub lines: usize,
    pub on_reports: Vec<(String, Report)>,
}

/// Plays both sides of a pair at once and compares them.
pub fn run(pair: &Pair, sessions: &[&Session], base: &Options, keep: Option<&Path>) -> Result<Outcome, String> {
    let saves_in = keep.unwrap_or(&base.work);
    let on_saves = saves_in.join("saves-on");
    let off_saves = saves_in.join("saves-off");
    let options = |saves: &PathBuf, side: &str| Options {
        keep_saves: Some(saves.clone()),
        unset: true,
        logs: base.logs.child(side),
        ..base.clone()
    };
    let (on_options, off_options) = (options(&on_saves, "on"), options(&off_saves, "off"));
    crate::make_dirs(&on_options.logs);
    crate::make_dirs(&off_options.logs);
    let mut jobs = Vec::new();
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
        let (a, b) = (&off.lines, &on.lines);
        lines += b.len();
        if a != b {
            failed = true;
            println!("{}: {} and {} differ:", s.name, pair.label_off, pair.label_on);
            for l in a {
                if !b.contains(l) {
                    println!("-{l}");
                }
            }
            for l in b {
                if !a.contains(l) {
                    println!("+{l}");
                }
            }
            show_saves(s, &off_saves, &on_saves);
        }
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
