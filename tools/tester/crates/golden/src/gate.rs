//! The gate: every check a push to main needs, as one pool of jobs.
//!
//! The game is built with stable Rust in a cargo target directory (`target` by
//! default). As soon as it is built, the workspace's tests, its session
//! verification and its save round trips start side by side, each a process of
//! its own (`cargo test` of each workspace member and the shell scripts' tests,
//! or this tool's `golden verify` and `golden roundtrip`) whose output goes to a
//! file and shows only if it fails. Beside them run the tooling's tests and the
//! workspace's formatting check.
//! What does the work in them, games and tests, takes the machine's build and
//! test slots (`crate::slots`), which keep the machine full but never
//! overloaded. The first job to fail ends all the others.
//!
//! A check that passed before on the same inputs passes again without running
//! (`crate::reuse`): a session, a save's round trip, the workspace's tests and
//! the formatting check. `--fresh` reuses nothing.
//!
//! A phase's time is its wall span, from its first job's start to its last's end,
//! which overlaps other phases'; its CPU time is what its processes used.

use crate::slots::{Request, Slots};
use crate::{absolute, check, heavy, key, mp, receipt, repo_root, reuse, sessions, verify};
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Condvar, Mutex};
use std::time::{Duration, Instant};

const USAGE: &str = "usage: golden gate [--no-build] [--fresh] [<target dir>]";

/// The workspace members whose tests play the game in child processes on every
/// CPU (the rule tests, the saves' loads and the runs of the game's executable):
/// they take the whole shared pool.
const HEAVY_PACKAGES: [&str; 4] = ["civ3-app", "civ3-game", "civ3-game-runs", "civ3-ui"];
/// How long a member's tests may take to build, and to run once they have their
/// slots.
const TEST_BUILD_LIMIT: Duration = Duration::from_secs(3600);
const TEST_LIMIT: Duration = Duration::from_secs(1800);

/// A command that builds or tests the tree, with stable Rust whatever rustup's
/// default.
fn stable(program: &str) -> Command {
    let mut cmd = Command::new(program);
    cmd.env("RUSTUP_TOOLCHAIN", "stable");
    cmd
}

/// The lines of a job's output worth showing when it fails: its last 200.
fn shown(log: &Path) -> String {
    let text = String::from_utf8_lossy(&std::fs::read(log).unwrap_or_default()).into_owned();
    let lines: Vec<&str> = text.lines().collect();
    lines[lines.len().saturating_sub(200)..].join("\n")
}

/// The packages of the workspace at `repo`, its root manifest's members, so that
/// one added later has its tests run too.
fn workspace_packages(repo: &Path) -> Result<Vec<String>, String> {
    let read = |p: &Path| std::fs::read_to_string(p).map_err(|e| format!("{}: {e}", p.display()));
    let root = read(&repo.join("Cargo.toml"))?;
    let members = root.split_once("\nmembers = [").and_then(|(_, rest)| rest.split_once(']')).map(|(list, _)| list)
        .ok_or("Cargo.toml: no members = [...] in its [workspace]")?;
    let mut packages = Vec::new();
    for member in members.split(',').map(|m| m.trim().trim_matches('"')).filter(|m| !m.is_empty()) {
        let manifest = repo.join(member).join("Cargo.toml");
        let text = read(&manifest)?;
        let name = text.split_once("[package]\nname = \"").and_then(|(_, rest)| rest.split_once('"')).map(|(name, _)| name)
            .ok_or_else(|| format!("{}: no name at the start of its [package]", manifest.display()))?;
        packages.push(name.to_owned());
    }
    Ok(packages)
}

/// A pass to keep once the run is over, if what it was keyed by still holds.
struct Pending {
    key: String,
    fields: Vec<(String, String)>,
    /// The key of the executable it ran, when it began.
    executable: Option<String>,
    /// Kept only if the inputs key did not change during the run.
    inputs: bool,
}

/// What the phases of one run share.
struct Gate {
    repo: PathBuf,
    /// The cargo target directory, and the game's executable in it.
    target: PathBuf,
    exe: PathBuf,
    /// The install that the tests play.
    game: PathBuf,
    start: Instant,
    work: PathBuf,
    /// A copy of this tool, which the jobs run: `cargo test` may build the original
    /// again meanwhile.
    tool: PathBuf,
    skip_build: bool,
    fresh: bool,
    store: reuse::Store,
    tester: String,
    environment: String,
    inputs: Option<String>,
    failure: Mutex<Option<String>>,
    drained: AtomicBool,
    running: Mutex<Vec<i32>>,
    times: Mutex<Vec<(String, String)>>,
    pending: Mutex<Vec<Pending>>,
}

impl Gate {
    fn now(&self) -> f64 {
        self.start.elapsed().as_secs_f64()
    }

    fn failed(&self) -> bool {
        self.failure.lock().unwrap().is_some()
    }

    /// Whether no more jobs start: a job failed, or the heavy runs drain.
    fn stopping(&self) -> bool {
        if heavy::draining().is_some() {
            self.drained.store(true, Ordering::SeqCst);
        }
        self.failed() || self.drained.load(Ordering::SeqCst)
    }

    /// The first failure ends the run: the other jobs end, and its output shows.
    fn fail(&self, phase: &str, why: &str, log: Option<&Path>) {
        {
            let mut f = self.failure.lock().unwrap();
            if f.is_some() {
                return;
            }
            *f = Some(format!("{phase}: {why}"));
        }
        let others = self.running.lock().unwrap().clone();
        heavy::end_processes(&others);
        if let Some(log) = log {
            eprintln!("--- {phase} output ({}) ---\n{}\n--- end of {phase} output ---", log.display(), shown(log));
        }
        println!("{phase}: FAIL at {:.1}s: {why}", self.now());
    }

    /// Runs a job with its output into `log`: the CPU seconds it used, or None where it
    /// failed (which ends the run), drained, or never started because the run is ending.
    fn job(&self, phase: &str, log: &Path, cmd: &mut Command) -> Option<f64> {
        self.job_within(phase, log, cmd, None)
    }

    /// A job that fails once it has run for `limit`, its processes ended.
    fn job_within(&self, phase: &str, log: &Path, cmd: &mut Command, limit: Option<Duration>) -> Option<f64> {
        if self.stopping() {
            return None;
        }
        let file = match std::fs::OpenOptions::new().create(true).append(true).open(log) {
            Ok(f) => f,
            Err(e) => {
                self.fail(phase, &format!("{}: {e}", log.display()), None);
                return None;
            }
        };
        let Ok(err) = file.try_clone() else {
            self.fail(phase, "cannot share the job's log", None);
            return None;
        };
        cmd.stdin(Stdio::null()).stdout(file).stderr(err);
        let child = {
            let mut running = self.running.lock().unwrap();
            if self.failed() {
                return None;
            }
            match cmd.spawn() {
                Ok(c) => {
                    running.push(c.id() as i32);
                    c
                }
                Err(e) => {
                    drop(running);
                    self.fail(phase, &format!("starting {cmd:?}: {e}"), None);
                    return None;
                }
            }
        };
        let pid = child.id() as i32;
        let mut status = 0;
        let mut usage = unsafe { std::mem::zeroed::<libc::rusage>() };
        let (ended, timed_out) = ((Mutex::new(false), Condvar::new()), AtomicBool::new(false));
        std::thread::scope(|scope| {
            if let Some(limit) = limit {
                let (ended, timed_out) = (&ended, &timed_out);
                scope.spawn(move || {
                    let (done, wake) = ended;
                    let (_done, wait) = wake.wait_timeout_while(done.lock().unwrap(), limit, |d| !*d).unwrap();
                    if wait.timed_out() {
                        timed_out.store(true, Ordering::SeqCst);
                        heavy::end_processes(&[pid]);
                    }
                });
            }
            while unsafe { libc::wait4(pid, &mut status, 0, &mut usage) } < 0 {
                if std::io::Error::last_os_error().raw_os_error() != Some(libc::EINTR) {
                    break;
                }
            }
            *ended.0.lock().unwrap() = true;
            ended.1.notify_all();
        });
        self.running.lock().unwrap().retain(|p| *p != pid);
        let seconds = |t: libc::timeval| t.tv_sec as f64 + t.tv_usec as f64 * 1e-6;
        let cpu = seconds(usage.ru_utime) + seconds(usage.ru_stime);
        let code = libc::WIFEXITED(status).then(|| libc::WEXITSTATUS(status));
        if code == Some(0) {
            return Some(cpu);
        }
        if self.failed() {
            return None;
        }
        if code == Some(heavy::DRAINED) {
            self.drained.store(true, Ordering::SeqCst);
            return None;
        }
        let how = match code {
            _ if timed_out.load(Ordering::SeqCst) => format!("timed out after {} s", limit.unwrap_or_default().as_secs()),
            Some(c) => format!("exit status {c}"),
            None => format!("signal {}", libc::WTERMSIG(status)),
        };
        let program = cmd.get_program().to_string_lossy().into_owned();
        let args: Vec<String> = cmd.get_args().map(|a| a.to_string_lossy().into_owned()).collect();
        let shown_args = if args.join(" ").len() > 300 { format!("{} ...", args.iter().take(4).cloned().collect::<Vec<_>>().join(" ")) } else { args.join(" ") };
        self.fail(phase, &format!("{program} {shown_args}: {how}"), Some(log));
        None
    }

    fn log(&self, phase: &str) -> PathBuf {
        self.work.join(format!("{}.log", phase.replace(['/', ' '], "-")))
    }

    /// Prints a phase that passed and keeps its times for the receipt.
    fn pass(&self, phase: &str, from: f64, cpu: f64, counts: Option<(usize, usize)>) {
        let to = self.now();
        let counted = counts.map_or(String::new(), |(ran, reused)| format!(", {ran} ran, {reused} reused"));
        println!("{phase}: PASS in {:.1}s ({cpu:.0} CPU-s{counted}; {from:.1}s to {to:.1}s)", to - from);
        self.times.lock().unwrap().push((format!("phase {phase}"), format!("{:.1}s wall, {cpu:.1} CPU-s{counted}, {from:.1}s to {to:.1}s", to - from)));
    }

    fn tool(&self, args: &[&str]) -> Command {
        let mut cmd = Command::new(&self.tool);
        cmd.arg("golden").args(args).env("CIV3_REPO", &self.repo);
        cmd
    }

    fn tooling_tests(&self) {
        let phase = "tooling unit tests";
        let from = self.now();
        let mut cmd = Command::new("cargo");
        cmd.current_dir(&self.repo).args(["test", "--workspace", "--release", "--locked", "--manifest-path"]).arg(self.repo.join("tools/tester/Cargo.toml"));
        // Its stand-in games take slots of a pool of their own rather than wait
        // behind the gate's real ones.
        let slots = self.work.join("tooling-slots");
        let _ = std::os::unix::fs::DirBuilderExt::mode(&mut std::fs::DirBuilder::new(), 0o700).create(&slots);
        cmd.env("CIV3R_SLOT_DIR", &slots);
        if let Some(cpu) = self.job(phase, &self.log(phase), &mut cmd) {
            self.pass(phase, from, cpu, None);
        }
    }

    /// A check of the source alone, keyed by the inputs key, the toolchain's
    /// identity (what `identity`'s commands print) and `own`: it runs `cmd`
    /// unless it passed before under that key.
    fn source_check(&self, phase: &str, identity: &[&[&str]], own: &[(String, String)], cmd: &mut Command) {
        let from = self.now();
        let keyed = match (&self.inputs, toolchain_identity(identity)) {
            (Some(inputs), Ok(identity)) => {
                let mut fields = vec![("kind".to_owned(), phase.to_owned()), ("inputs".to_owned(), inputs.clone()),
                    ("toolchain".to_owned(), identity), ("environment".to_owned(), self.environment.clone())];
                fields.extend(own.iter().cloned());
                let refs: Vec<(&str, &str)> = fields.iter().map(|(n, v)| (n.as_str(), v.as_str())).collect();
                Some((reuse::key(&refs), fields))
            }
            _ => None,
        };
        if let Some((key, _)) = &keyed && self.reused(key) {
            self.pass(phase, from, 0.0, Some((0, 1)));
            return;
        }
        if let Some(cpu) = self.job(phase, &self.log(phase), cmd) {
            if let Some((key, fields)) = keyed {
                self.pending.lock().unwrap().push(Pending { key, fields, executable: None, inputs: true });
            }
            self.pass(phase, from, cpu, Some((1, 0)));
        }
    }

    /// The workspace's formatting, with stable's rustfmt.
    fn format_check(&self) {
        let mut cmd = Command::new("cargo");
        cmd.current_dir(&self.repo).args(["+stable", "fmt", "--all", "--check", "--manifest-path"]).arg(self.repo.join("Cargo.toml"));
        self.source_check("rustfmt check", &[&["cargo", "+stable", "fmt", "--version"]], &[], &mut cmd);
    }

    /// Builds the game; whether it is ready for its tests.
    fn build(&self) -> bool {
        let phase = "build";
        if !self.skip_build {
            let from = self.now();
            let mut build = build_command(&self.repo, &self.target, "civ3-main");
            let Some(cpu) = self.job(phase, &self.log(phase), &mut build) else { return false };
            self.pass(phase, from, cpu, None);
        }
        !self.stopping()
    }

    /// What every result of the tree is keyed by besides itself, and the tree's
    /// executable's key (None where it can't be keyed, so nothing of it is reused).
    fn keys(&self) -> Result<(Vec<(String, String)>, Option<String>), String> {
        let exe = executable_key(&self.exe)?;
        let common = vec![
            ("tester".to_owned(), self.tester.clone()),
            ("environment".to_owned(), self.environment.clone()),
            ("game".to_owned(), reuse::game(&self.game)?),
            ("stamp comparable".to_owned(), reuse::stamp_comparable(&self.exe).to_string()),
        ];
        Ok((common, exe))
    }

    fn result_key(kind: &str, own: &[(String, String)], common: &[(String, String)], exe: &str) -> (String, Vec<(String, String)>) {
        let mut fields = vec![("kind".to_owned(), kind.to_owned())];
        fields.extend(own.iter().cloned());
        fields.push(("executable".to_owned(), exe.to_owned()));
        fields.extend(common.iter().cloned());
        let refs: Vec<(&str, &str)> = fields.iter().map(|(n, v)| (n.as_str(), v.as_str())).collect();
        (reuse::key(&refs), fields)
    }

    fn reused(&self, key: &str) -> bool {
        !self.fresh && self.store.has(key)
    }

    fn keep(&self, exe: &str, key: String, fields: Vec<(String, String)>, inputs: bool) {
        self.pending.lock().unwrap().push(Pending { key, fields, executable: Some(exe.to_owned()), inputs });
    }

    /// `cargo test` of a workspace member, with the install and the game's
    /// executable that the tests play.
    fn cargo_test(&self, package: &str, build_only: bool) -> Command {
        let mut cmd = stable("cargo");
        cmd.current_dir(&self.repo).args(["test", "--release", "--locked", "-p", package, "--target-dir"]).arg(&self.target);
        if build_only {
            cmd.arg("--no-run");
        }
        cmd.env("CIV3_DIR", &self.game).env("CIV3_GAME", &self.exe);
        cmd
    }

    /// The workspace's tests: each member's `cargo test` and the shell scripts'
    /// tests. Each member's tests are built first, one member at a time, as each
    /// takes its own selection of features; then they all run side by side, each
    /// in the shared pool's slots.
    fn workspace_tests(&self, common: &[(String, String)], exe: Option<&str>) {
        let phase = "workspace tests";
        let from = self.now();
        let packages = match workspace_packages(&self.repo) {
            Ok(p) => p,
            Err(e) => return self.fail(phase, &e, None),
        };
        let slot = self.target.join("release/civ3-slot");
        let scripts: Vec<(&str, Vec<PathBuf>)> = vec![
            ("heavy", vec![self.repo.join("tools/tests/heavy_test.sh")]),
            ("hooks", vec![self.repo.join("tools/tests/hooks_test.sh")]),
            ("slots", vec![self.repo.join("tools/tests/slots_test.sh"), slot.clone()]),
        ];
        // The tests read the whole repository (json_ban, the scripts' tests), so
        // they are keyed by its inputs key, and by what runs them.
        let mut runs: Vec<String> = packages.iter().map(|p| format!("cargo test --release --locked -p {p}")).collect();
        runs.extend(scripts.iter().map(|(name, _)| format!("script {name}")));
        let identity = toolchain_identity(&[&["rustc", "+stable", "-vV"], &["cargo", "+stable", "-vV"]]);
        let keyed = match (exe, &self.inputs, identity) {
            (Some(exe), Some(inputs), Ok(toolchain)) => Some(Self::result_key("workspace tests", &[
                ("inputs".into(), inputs.clone()), ("toolchain".into(), toolchain), ("runs".into(), runs.join("; ")),
            ], common, exe)),
            _ => None,
        };
        if let Some((key, _)) = &keyed && self.reused(key) {
            self.pass(phase, from, 0.0, Some((0, 1)));
            return;
        }
        let log = self.log(phase);
        let mut cpu = 0.0;
        let mut slot_build = build_command(&self.repo, &self.target, "civ3-slot");
        let Some(c) = self.job(phase, &log, &mut slot_build) else { return };
        cpu += c;
        for package in &packages {
            let Some(c) = self.job_within(phase, &log, &mut self.cargo_test(package, true), Some(TEST_BUILD_LIMIT)) else { return };
            cpu += c;
        }
        let total = Mutex::new(cpu);
        let all_passed = AtomicBool::new(true);
        std::thread::scope(|scope| {
            for package in &packages {
                let (total, all_passed) = (&total, &all_passed);
                scope.spawn(move || {
                    let request = if HEAVY_PACKAGES.contains(&package.as_str()) { Request::All } else { Request::ONE };
                    let slots = match Slots::acquire(request) {
                        Ok(s) => s,
                        Err(_) if heavy::drain_requested() => {
                            self.drained.store(true, Ordering::SeqCst);
                            all_passed.store(false, Ordering::SeqCst);
                            return;
                        }
                        Err(e) => {
                            all_passed.store(false, Ordering::SeqCst);
                            return self.fail(phase, &e, None);
                        }
                    };
                    let mut cmd = self.cargo_test(package, false);
                    slots.inherit(&mut cmd, false);
                    let log = self.log(&format!("{phase} {package}"));
                    match self.job_within(phase, &log, &mut cmd, Some(TEST_LIMIT)) {
                        Some(c) => *total.lock().unwrap() += c,
                        None => all_passed.store(false, Ordering::SeqCst),
                    }
                });
            }
            for (name, args) in &scripts {
                let (total, all_passed) = (&total, &all_passed);
                scope.spawn(move || {
                    let mut cmd = Command::new("bash");
                    cmd.current_dir(&self.repo).args(args);
                    let log = self.log(&format!("{phase} {name}"));
                    match self.job_within(phase, &log, &mut cmd, Some(TEST_LIMIT)) {
                        Some(c) => *total.lock().unwrap() += c,
                        None => all_passed.store(false, Ordering::SeqCst),
                    }
                });
            }
        });
        if !all_passed.load(Ordering::SeqCst) {
            return;
        }
        if let (Some((key, fields)), Some(exe)) = (keyed, exe) && !self.skip_build {
            self.keep(exe, key, fields, true);
        }
        self.pass(phase, from, total.into_inner().unwrap(), Some((1, 0)));
    }

    /// Runs `golden <command> --passed=<file> <names>` for what can't be reused,
    /// keeping a pass for each name it passed.
    fn checks(&self, phase: &str, command: &str, select: &str, all: Vec<(String, String, Vec<(String, String)>)>, keyed_exe: bool) {
        let from = self.now();
        let mut run = Vec::new();
        let mut keyed = Vec::new();
        let mut reused = 0;
        for (name, key, fields) in all {
            if keyed_exe && self.reused(&key) {
                reused += 1;
            } else {
                run.push(name.clone());
                keyed.push((name, key, fields));
            }
        }
        let mut cpu = 0.0;
        if !run.is_empty() {
            let passed_file = self.work.join(format!("{}.passed", phase.replace(['/', ' '], "-")));
            let dir = self.exe.display().to_string();
            let selected = format!("{select}{}", run.join(","));
            let mut cmd = self.tool(&[command, "--no-build", &selected, &format!("--passed={}", passed_file.display()), &dir]);
            let ran = self.job(phase, &self.log(phase), &mut cmd);
            let passed = std::fs::read_to_string(&passed_file).unwrap_or_default();
            let passed: std::collections::BTreeSet<&str> = passed.lines().collect();
            for (name, key, fields) in keyed {
                if keyed_exe && passed.contains(name.as_str()) && let Some((_, exe)) = fields.iter().find(|(n, _)| n == "executable") {
                    let exe = exe.clone();
                    self.keep(&exe, key, fields, false);
                }
            }
            let Some(c) = ran else { return };
            cpu = c;
        }
        self.pass(phase, from, cpu, Some((run.len(), reused)));
    }

    fn sessions(&self, common: &[(String, String)], exe: Option<&str>) -> Result<(), String> {
        let (keyed_exe, exe) = (exe.is_some(), exe.unwrap_or("none"));
        let recorded = verify::load(&self.repo)?;
        let lines = |l: &[String]| crate::save::sha256(l.join("\n").as_bytes());
        let mut all = Vec::new();
        for s in sessions::load(&self.repo)?.iter() {
            let own = [("session".into(), format!("sp/{}", s.name)), ("definition".into(), key::session_key(s, &self.repo)?),
                ("expected".into(), lines(&recorded.sp.get(&s.name).ok_or_else(|| format!("sp/{}: not in {}", s.name, verify::FILE))?.lines))];
            let (k, f) = Self::result_key("session", &own, common, exe);
            all.push((format!("sp/{}", s.name), k, f));
        }
        for s in mp::load(&self.repo)?.iter() {
            let own = [("session".into(), format!("mp/{}", s.name)), ("definition".into(), key::mp_session_key(s, &self.repo)?),
                ("expected".into(), lines(&recorded.mp.get(&s.name).ok_or_else(|| format!("mp/{}: not in {}", s.name, verify::FILE))?.lines))];
            let (k, f) = Self::result_key("session", &own, common, exe);
            all.push((format!("mp/{}", s.name), k, f));
        }
        self.checks("session hashes", "verify", "--sessions=", all, keyed_exe);
        Ok(())
    }

    fn round_trips(&self, common: &[(String, String)], exe: Option<&str>) -> Result<(), String> {
        let (keyed_exe, exe) = (exe.is_some(), exe.unwrap_or("none"));
        let mut all = Vec::new();
        for (stem, s) in sessions::save_sessions(&self.repo)? {
            if crate::roundtrip::SKIPPED.iter().any(|(n, _)| *n == stem) {
                continue;
            }
            let save = self.repo.join(s.save.as_deref().unwrap_or_default());
            let data = std::fs::read(&save).map_err(|e| format!("{}: {e}", save.display()))?;
            let own = [("save".into(), stem.clone()), ("file".into(), crate::save::sha256(&data))];
            let (k, f) = Self::result_key("roundtrip", &own, common, exe);
            all.push((stem, k, f));
        }
        self.checks("save round trip", "roundtrip", "--saves=", all, keyed_exe);
        Ok(())
    }

    /// The tree's tests, side by side, once it is built.
    fn test(&self) {
        let (common, exe) = match self.keys() {
            Ok(k) => k,
            Err(e) => {
                self.fail("keys", &e, None);
                return;
            }
        };
        if exe.is_none() {
            println!("the build keeps no record of what {} was linked from, so nothing of it is reused", check::ON);
        }
        std::thread::scope(|scope| {
            scope.spawn(|| self.workspace_tests(&common, exe.as_deref()));
            let sessions = scope.spawn(|| self.sessions(&common, exe.as_deref()));
            if let Err(e) = self.round_trips(&common, exe.as_deref()) {
                self.fail("save round trip", &e, None);
            }
            if let Err(e) = sessions.join().expect("the sessions' phase doesn't panic") {
                self.fail("session hashes", &e, None);
            }
        });
    }
}

/// `cargo build` of a package of the checkout as the gate builds it, with stable
/// Rust.
fn build_command(repo: &Path, target: &Path, package: &str) -> Command {
    let mut cmd = check::cargo_build(repo, target, package);
    cmd.env("RUSTUP_TOOLCHAIN", "stable");
    cmd
}

/// The key of the game's executable, as `crate::reuse` makes it; None where it
/// can't be keyed. What the key was made of is kept beside it.
fn executable_key(exe: &Path) -> Result<Option<String>, String> {
    let dir = exe.parent().unwrap_or(exe);
    let mut hashes = reuse::FileHashes::load(dir.join("civ3-gate-hashes.txt"));
    let keyed = reuse::executable(exe, &mut hashes)?;
    hashes.save();
    if let Some((_, manifest)) = &keyed {
        let path = dir.join("civ3-gate-key.txt");
        std::fs::write(&path, manifest).map_err(|e| format!("{}: {e}", path.display()))?;
    }
    Ok(keyed.map(|(key, _)| key))
}

/// What the commands print, which names a toolchain's versions, or why one
/// could not run (a toolchain that isn't installed, without rustup).
fn toolchain_identity(commands: &[&[&str]]) -> Result<String, String> {
    let mut text = String::new();
    for c in commands {
        let out = Command::new(c[0]).args(&c[1..]).stdin(Stdio::null()).output().map_err(|e| format!("{}: {e}", c.join(" ")))?;
        if !out.status.success() {
            return Err(format!("{}: {}", c.join(" "), String::from_utf8_lossy(&out.stderr).trim()));
        }
        text += &String::from_utf8_lossy(&out.stdout);
    }
    Ok(text)
}

struct GateArgs {
    skip_build: bool,
    fresh: bool,
    target: PathBuf,
}

fn parse_args(args: &[String]) -> Result<GateArgs, &'static str> {
    let (mut skip_build, mut fresh) = (false, false);
    let mut dirs = Vec::new();
    for a in args {
        match a.as_str() {
            "--no-build" => skip_build = true,
            "--fresh" => fresh = true,
            _ if a.starts_with('-') => return Err(USAGE),
            _ => dirs.push(a.as_str()),
        }
    }
    let target = match dirs.as_slice() {
        [] => absolute(crate::DEFAULT_BUILD),
        [target] => absolute(target),
        _ => return Err(USAGE),
    };
    Ok(GateArgs { skip_build, fresh, target })
}

/// The untracked files at `root` that would change the receipt key: those not
/// ignored and not Markdown, which `tools/hooks/inputs-tree.sh` drops. A receipt
/// keyed with any of them matches no commit made without them, so the gate refuses
/// to start rather than pass and leave a receipt that no push can use. A directory
/// without its own `.git` (a `git archive` copy, Boat's snapshot) has none: all of
/// its files are its content.
fn untracked_inputs(root: &Path) -> Result<Vec<String>, String> {
    if !root.join(".git").exists() {
        return Ok(Vec::new());
    }
    let out = Command::new("git")
        .arg("-C")
        .arg(root)
        .args(["ls-files", "--others", "--exclude-standard", "-z", "--", ":(exclude,top,glob)**/*.md"])
        .env_remove("GIT_DIR")
        .env_remove("GIT_WORK_TREE")
        .env_remove("GIT_INDEX_FILE")
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("git ls-files: {e}"))?;
    if !out.status.success() {
        return Err(format!("git ls-files: {}", String::from_utf8_lossy(&out.stderr).trim()));
    }
    Ok(out.stdout.split(|&b| b == 0).filter(|f| !f.is_empty()).map(|f| String::from_utf8_lossy(f).into_owned()).collect())
}

fn refuse_untracked(files: &[String]) -> Result<(), String> {
    if files.is_empty() {
        return Ok(());
    }
    let mut msg = String::from("refused: untracked files would key the receipt to content no commit has:\n");
    for f in files {
        msg += &format!("  {f}\n");
    }
    msg += "commit, delete, or ignore them (.git/info/exclude for local files) and run again";
    Err(msg)
}

pub fn command(args: &[String]) -> i32 {
    let opts = parse_args(args).unwrap_or_else(|e| crate::die(e));
    let repo = repo_root().canonicalize().unwrap_or_else(|e| crate::die(&format!("source tree: {e}")));
    untracked_inputs(&repo).and_then(|f| refuse_untracked(&f)).unwrap_or_else(|e| crate::die(&e));
    let lock = heavy::acquire("golden gate", &[opts.target.as_path()]);
    let work = crate::Work::new();
    let start = Instant::now();
    let start_key = receipt::key(&repo);
    let tool = work.0.join("civ3-golden");
    let prepared = verify::preflight(&repo, false, false, &None)
        .and_then(|()| std::env::current_exe().map_err(|e| format!("this tool: {e}")))
        .and_then(|exe| std::fs::copy(&exe, &tool).map_err(|e| format!("{}: {e}", tool.display())))
        .and_then(|_| reuse::tester(&repo));
    let tester = match prepared {
        Ok(t) => t,
        Err(e) => {
            heavy::release(lock);
            eprintln!("FAIL in {:.1}s: {e}", start.elapsed().as_secs_f64());
            return 1;
        }
    };
    let gate = Gate {
        exe: opts.target.join("release").join(check::ON),
        game: std::env::var_os("CIV3_DIR").map_or_else(|| repo.join("game_gog"), PathBuf::from),
        repo: repo.clone(),
        target: opts.target.clone(),
        start,
        work: work.0.clone(),
        tool,
        skip_build: opts.skip_build,
        fresh: opts.fresh,
        store: reuse::Store::new(reuse::dir()),
        tester,
        environment: reuse::environment(),
        inputs: start_key.as_ref().ok().cloned(),
        failure: Mutex::new(None),
        drained: AtomicBool::new(false),
        running: Mutex::new(Vec::new()),
        times: Mutex::new(Vec::new()),
        pending: Mutex::new(Vec::new()),
    };
    std::thread::scope(|scope| {
        scope.spawn(|| gate.tooling_tests());
        scope.spawn(|| gate.format_check());
        if gate.build() {
            gate.test();
        }
    });
    let end_key = receipt::key(&repo);
    let inputs_held = matches!((&start_key, &end_key), (Ok(a), Ok(b)) if a == b);
    let (mut ran, mut reused) = (0, 0);
    keep_passes(&gate, inputs_held);
    for (_, v) in gate.times.lock().unwrap().iter() {
        let count = |word: &str| v.split(", ").find_map(|p| p.strip_suffix(word)?.trim().parse::<usize>().ok()).unwrap_or(0);
        ran += count(" ran");
        reused += count(" reused");
    }
    heavy::release(lock);
    let elapsed = start.elapsed().as_secs_f64();
    if let Some(why) = gate.failure.lock().unwrap().clone() {
        eprintln!("FAIL in {elapsed:.1}s: {why}");
        return 1;
    }
    if gate.drained.load(Ordering::SeqCst) {
        eprintln!("drained: `golden stop` was asked by {}; the jobs that ran have ended", heavy::draining().unwrap_or_else(|| "someone, since resumed".into()));
        println!("DRAINED in {elapsed:.1}s");
        return heavy::DRAINED;
    }
    println!("checks: {ran} ran, {reused} reused{}", if opts.fresh { " (--fresh)" } else { "" });
    let partial = |why: String| {
        eprintln!("no gate receipt: {why}");
        println!("PARTIAL in {elapsed:.1}s");
        3
    };
    if opts.skip_build {
        return partial("--no-build skipped compiling".into());
    }
    let (start_key, end_key) = match (start_key, end_key) {
        (Ok(a), Ok(b)) => (a, b),
        (Err(e), _) | (_, Err(e)) => return partial(e),
    };
    if let Some(why) = receipt::changed(&start_key, &end_key) {
        return partial(why);
    }
    let mut r = receipt::Receipt::new("gate", &end_key);
    r.describe(&repo);
    r.add("checks", format!("{ran} ran, {reused} reused{}", if opts.fresh { ", --fresh" } else { "" }));
    for (k, v) in gate.times.lock().unwrap().drain(..) {
        r.add(&k, v);
    }
    match r.write(&receipt::dir(), None) {
        Ok(path) => eprintln!("receipt: {}", path.display()),
        Err(e) => eprintln!("no gate receipt: {}: {e}", receipt::dir().display()),
    }
    println!("PASS in {elapsed:.1}s");
    0
}

/// Keeps the passes of the run whose keys still hold: the game's executable as it
/// was when its checks began, and for the workspace's tests and the formatting
/// check, the inputs too.
fn keep_passes(gate: &Gate, inputs_held: bool) {
    let pending = std::mem::take(&mut *gate.pending.lock().unwrap());
    let mut now: Option<Option<String>> = None;
    let mut kept = 0;
    for p in pending {
        if p.inputs && !inputs_held {
            continue;
        }
        if let Some(exe) = &p.executable {
            let current = now.get_or_insert_with(|| executable_key(&gate.exe).ok().flatten());
            if current.as_deref() != Some(exe.as_str()) {
                continue;
            }
        }
        match gate.store.put(&p.key, &p.fields) {
            Ok(()) => kept += 1,
            Err(e) => eprintln!("{}: {e}", reuse::dir().display()),
        }
    }
    if kept > 0 {
        gate.store.prune_default();
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parse_args_flags_and_dirs() {
        let a = parse_args(&[]).unwrap();
        assert!(!a.skip_build && !a.fresh);
        assert!(parse_args(&["--fresh".into()]).unwrap().fresh);
        assert!(a.target.ends_with("target"));

        let b = parse_args(&["--no-build".into(), "b".into()]).unwrap();
        assert!(b.skip_build);
        assert!(b.target.ends_with("b"));

        assert!(parse_args(&["--full".into()]).is_err());
        assert!(parse_args(&["--bogus".into()]).is_err());
        assert!(parse_args(&["one".into(), "two".into()]).is_err());
    }

    #[test]
    fn the_game_builds_with_stable_rust_in_its_checkout() {
        let args = |c: &Command| c.get_args().map(|a| a.to_string_lossy().into_owned()).collect::<Vec<_>>();
        let envs = |c: &Command| c.get_envs().map(|(k, v)| format!("{}={}", k.to_string_lossy(), v.unwrap_or_default().to_string_lossy())).collect::<Vec<_>>();
        let cmd = build_command(Path::new("/src"), Path::new("/tmp/target"), "civ3-main");
        assert_eq!(cmd.get_program(), "cargo");
        assert_eq!(cmd.get_current_dir(), Some(Path::new("/src")), "the checkout's cargo configuration");
        assert_eq!(args(&cmd)[..7], ["build", "--release", "--locked", "-p", "civ3-main", "--target-dir", "/tmp/target"]);
        assert_eq!(envs(&cmd), ["RUSTUP_TOOLCHAIN=stable"]);
    }

    #[test]
    fn every_workspace_member_has_its_tests_run() {
        let packages = workspace_packages(&repo_root()).unwrap();
        for p in ["civ3-app", "civ3-game", "civ3-main", "civ3-stamp", "civ3-slot"] {
            assert!(packages.iter().any(|q| q == p), "{p} in {packages:?}");
        }
        for p in HEAVY_PACKAGES {
            assert!(packages.iter().any(|q| q == p), "the heavy {p} is a member");
        }
    }

    #[test]
    fn untracked_inputs_are_refused() {
        let dir = std::env::temp_dir().join(format!("civ3-gate-untracked-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(dir.join("docs")).unwrap();
        let git = |args: &[&str]| assert!(Command::new("git").arg("-C").arg(&dir).args(args).status().unwrap().success());
        assert!(untracked_inputs(&dir).unwrap().is_empty(), "no .git: a copy has no untracked files");
        git(&["init", "-q"]);
        std::fs::write(dir.join(".gitignore"), "build/\n").unwrap();
        git(&["add", ".gitignore"]);
        std::fs::create_dir_all(dir.join("build")).unwrap();
        std::fs::write(dir.join("build/out.o"), "").unwrap();
        std::fs::write(dir.join("docs/notes.md"), "").unwrap();
        assert!(untracked_inputs(&dir).unwrap().is_empty(), "ignored and Markdown files are no inputs");
        assert!(refuse_untracked(&[]).is_ok());
        std::fs::write(dir.join("docs/scratch.sh"), "").unwrap();
        std::fs::write(dir.join("test.sh"), "").unwrap();
        let mut found = untracked_inputs(&dir).unwrap();
        found.sort();
        assert_eq!(found, ["docs/scratch.sh", "test.sh"]);
        let msg = refuse_untracked(&found).unwrap_err();
        assert!(msg.contains("  docs/scratch.sh\n") && msg.contains("  test.sh\n"), "{msg}");
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
