//! The gate: every check a push to main needs, as one pool of jobs.
//!
//! The trees build side by side. As soon as a tree is built, its ctest, its
//! session verification and its save round trips start, beside every other
//! tree's, each a process of its own (ctest, or this tool's `golden verify` and
//! `golden roundtrip`) whose output goes to a file and shows only if it fails.
//! What does the work in them, compiles, links, games and heavy tests, takes the
//! machine's build and test slots (`crate::slots`), which keep the machine full
//! but never overloaded. The first job to fail ends all the others.
//!
//! A check that passed before on the same inputs passes again without running
//! (`crate::reuse`): a session per tree, a save's round trip per tree, a tree's
//! ctest. `--fresh` reuses nothing.
//!
//! A phase's time is its wall span, from its first job's start to its last's end,
//! which overlaps other phases'; its CPU time is what its processes used.

use crate::{absolute, check, heavy, key, mp, receipt, repo_root, reuse, sessions, verify};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::Mutex;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::Instant;

const USAGE: &str = "usage: golden gate [--no-build] [--full] [--fresh] [<GCC build dir> <Clang build dir>]";

/// Curated per-push session subset for sanitizer builds: 9 SP and 5 MP sessions
/// (`newgame` and `scenario` select both SP and MP) covering gameplay, UI,
/// map generation, saves, FFmpeg video, teleports, and ENet multiplayer.
/// `--full` runs all 134 SP and 35 MP sessions under each sanitizer.
const SANITIZER_SESSIONS: &[&str] = &[
    "mode_refresh",
    "benchmark",
    "newgame",
    "telepads",
    "advisors",
    "wondermovie",
    "savedialog",
    "victory",
    "scenario",
    "lan",
    "directip",
    "refused",
];

fn sibling_build(base: &Path, suffix: &str) -> PathBuf {
    let mut name = base.file_name().unwrap_or_default().to_os_string();
    name.push("-");
    name.push(suffix);
    base.with_file_name(name)
}

fn check_repo(repo: &Path, build: &Path) -> Result<bool, String> {
    let configured = build.join("CMakeCache.txt").is_file();
    if configured {
        let source = check::cached(build, "CMAKE_HOME_DIRECTORY");
        let canonical_source = source.as_deref().and_then(|p| Path::new(p).canonicalize().ok());
        if canonical_source.as_deref() != Some(repo) {
            return Err(format!("{} was configured from {}, expected {}", build.display(),
                source.as_deref().unwrap_or("an unknown source tree"), repo.display()));
        }
        if check::cached(build, "CMAKE_GENERATOR").as_deref() != Some("Ninja") {
            return Err(format!("{}: the gate builds with Ninja, and this tree was configured for another generator", build.display()));
        }
    }
    Ok(configured)
}

fn check_compiler(build: &Path, compiler_id: &str) -> Result<(), String> {
    let id = check::cached(build, "CIV3_CXX_COMPILER_ID");
    if id.as_deref() != Some(compiler_id) && !(compiler_id == "Clang" && id.as_deref() == Some("AppleClang")) {
        return Err(format!("{}: expected compiler {compiler_id}, found {}", build.display(),
            id.as_deref().unwrap_or("no compiler ID")));
    }
    Ok(())
}

fn check_sanitizer_setting(build: &Path, expected: &str) -> Result<(), String> {
    let actual = check::cached(build, "CIV3_SANITIZER").unwrap_or_else(|| "none".into());
    if actual != expected {
        return Err(format!("{}: expected CIV3_SANITIZER={expected}, found {actual}", build.display()));
    }
    Ok(())
}

/// A build tree the gate checks, and what it checks there.
struct Tree {
    /// `g++`, `clang++ memory` and so on: the start of its phases' names.
    label: String,
    dir: PathBuf,
    cc: &'static str,
    cxx: &'static str,
    compiler_id: &'static str,
    sanitizer: &'static str,
    /// Only `SANITIZER_SESSIONS`, not all of them.
    subset: bool,
    roundtrip: bool,
}

impl Tree {
    fn regular(dir: &Path, cc: &'static str, cxx: &'static str, compiler_id: &'static str) -> Tree {
        Tree { label: cxx.into(), dir: dir.to_owned(), cc, cxx, compiler_id, sanitizer: "none", subset: false, roundtrip: true }
    }

    fn sanitized(dir: PathBuf, cc: &'static str, cxx: &'static str, compiler_id: &'static str, sanitizer: &'static str, subset: bool) -> Tree {
        Tree { label: format!("{cxx} {sanitizer}"), dir, cc, cxx, compiler_id, sanitizer, subset, roundtrip: false }
    }

    fn configure(&self, repo: &Path) -> Command {
        let mut cmd = Command::new("cmake");
        cmd.arg("-S").arg(repo).arg("-B").arg(&self.dir)
            .args(["-G", "Ninja", "-DCMAKE_BUILD_TYPE=RelWithDebInfo"])
            .arg(format!("-DCMAKE_C_COMPILER={}", self.cc))
            .arg(format!("-DCMAKE_CXX_COMPILER={}", self.cxx));
        if self.sanitizer != "none" {
            cmd.args(["-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O1 -g1 -DNDEBUG", "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O1 -g1 -DNDEBUG"])
                .arg(format!("-DCIV3_SANITIZER={}", self.sanitizer));
        }
        cmd
    }

    fn ctest(&self, jobs: usize) -> Command {
        let mut cmd = Command::new("ctest");
        cmd.arg("--test-dir").arg(&self.dir).args(["--output-on-failure", "--no-tests=error", "--stop-on-failure"]);
        if self.sanitizer != "none" {
            // Regular GCC and Clang phases already run json_ban; under MSan
            // instrumented std::regex over the repo takes minutes while
            // json_ban_self still exercises the checker binary under sanitizers.
            cmd.args(["-E", "^json_ban$"]);
        }
        cmd.arg("--parallel").arg(jobs.to_string());
        if self.sanitizer == "address-undefined" {
            cmd.env("UBSAN_OPTIONS", "print_stacktrace=1:halt_on_error=1");
        }
        cmd
    }

    fn sessions_phase(&self) -> String {
        format!("{} {}", self.label, if self.subset { "session subset" } else { "session hashes" })
    }
}

/// The lines of a job's output worth showing when it fails: from ninja's first
/// failed edge on, or the end, without its progress lines.
fn shown(log: &Path) -> String {
    let text = String::from_utf8_lossy(&std::fs::read(log).unwrap_or_default()).into_owned();
    let progress = |l: &str| l.starts_with('[') && l.split_once("] ").is_some_and(|(n, _)| n[1..].split_once('/').is_some_and(|(a, b)| a.parse::<u64>().is_ok() && b.parse::<u64>().is_ok()));
    let lines: Vec<&str> = text.lines().filter(|l| !progress(l)).collect();
    let from = lines.iter().position(|l| l.starts_with("FAILED: ")).unwrap_or(lines.len().saturating_sub(200));
    lines[from..].join("\n")
}

/// A pass to keep once the run is over, if what it was keyed by still holds.
struct Pending {
    key: String,
    fields: Vec<(String, String)>,
    /// The tree whose executable it ran, and that executable's key when it began.
    executable: Option<(PathBuf, String)>,
    /// Kept only if the inputs key did not change during the run.
    inputs: bool,
}

/// What the phases of one run share.
struct Gate {
    repo: PathBuf,
    start: Instant,
    work: PathBuf,
    /// A copy of this tool, which the jobs run: `cargo test` may build the original
    /// again meanwhile.
    tool: PathBuf,
    jobs: usize,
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
        while unsafe { libc::wait4(pid, &mut status, 0, &mut usage) } < 0 {
            if std::io::Error::last_os_error().raw_os_error() != Some(libc::EINTR) {
                break;
            }
        }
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
        cmd.args(["test", "--workspace", "--release", "--locked", "--manifest-path"]).arg(self.repo.join("tools/tester/Cargo.toml"));
        // Its stand-in games take slots of a pool of their own rather than wait
        // behind the gate's real ones.
        let slots = self.work.join("tooling-slots");
        let _ = std::os::unix::fs::DirBuilderExt::mode(&mut std::fs::DirBuilder::new(), 0o700).create(&slots);
        cmd.env("CIV3R_SLOT_DIR", &slots);
        if let Some(cpu) = self.job(phase, &self.log(phase), &mut cmd) {
            self.pass(phase, from, cpu, None);
        }
    }

    /// Configures the tree where it isn't and builds it; whether it is ready
    /// for its tests.
    fn build(&self, t: &Tree) -> bool {
        let phase = format!("{} build", t.label);
        let configured = match check_repo(&self.repo, &t.dir).and_then(|c| {
            if c { check_sanitizer_setting(&t.dir, t.sanitizer)?; }
            Ok(c)
        }) {
            Ok(c) => c,
            Err(e) => {
                self.fail(&phase, &e, None);
                return false;
            }
        };
        if !self.skip_build {
            let from = self.now();
            let log = self.log(&phase);
            let mut cpu = 0.0;
            if !configured {
                let Some(c) = self.job(&phase, &log, &mut t.configure(&self.repo)) else { return false };
                cpu += c;
            }
            let mut build = Command::new("cmake");
            build.arg("--build").arg(&t.dir).arg("--parallel").arg(self.jobs.to_string());
            let Some(c) = self.job(&phase, &log, &mut build) else { return false };
            cpu += c;
            self.pass(&phase, from, cpu, None);
        }
        if let Err(e) = check_compiler(&t.dir, t.compiler_id).and_then(|()| check_sanitizer_setting(&t.dir, t.sanitizer)) {
            self.fail(&phase, &e, None);
            return false;
        }
        !self.stopping()
    }

    /// What every result of the tree is keyed by besides itself, and the tree's
    /// executable's key (None where it can't be keyed, so nothing of it is reused).
    fn keys(&self, t: &Tree) -> Result<(Vec<(String, String)>, Option<String>), String> {
        let game = check::cached(&t.dir, "CIV3_DIR").map(PathBuf::from)
            .unwrap_or_else(|| std::env::var_os("CIV3_DIR").map_or_else(|| self.repo.join("game_gog"), PathBuf::from));
        let mut hashes = reuse::FileHashes::load(t.dir.join("civ3-gate-hashes.txt"));
        let exe = reuse::executable(&t.dir, &self.repo, check::ON, &mut hashes)?.map(|(k, _)| k);
        hashes.save();
        let common = vec![
            ("tester".to_owned(), self.tester.clone()),
            ("environment".to_owned(), self.environment.clone()),
            ("game".to_owned(), reuse::game(&game)?),
            ("compiler".to_owned(), t.compiler_id.to_owned()),
            ("sanitizer".to_owned(), t.sanitizer.to_owned()),
            ("stamp comparable".to_owned(), reuse::stamp_comparable(&t.dir).to_string()),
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

    fn keep(&self, t: &Tree, exe: &str, key: String, fields: Vec<(String, String)>, inputs: bool) {
        self.pending.lock().unwrap().push(Pending { key, fields, executable: Some((t.dir.clone(), exe.to_owned())), inputs });
    }

    fn ctest(&self, t: &Tree, common: &[(String, String)], exe: Option<&str>) {
        let phase = format!("{} ctest", t.label);
        let from = self.now();
        let mut cmd = t.ctest(self.jobs);
        let mut args: Vec<String> = cmd.get_args().map(|a| a.to_string_lossy().into_owned()).collect();
        args.extend(cmd.get_envs().map(|(k, v)| format!("{}={}", k.to_string_lossy(), v.map(|v| v.to_string_lossy().into_owned()).unwrap_or_default())));
        // The tests read the whole repository (json_ban, the scripts' tests), so
        // they are keyed by its inputs key besides the tree.
        let keyed = match (exe, &self.inputs, reuse::tree(&t.dir)) {
            (Some(exe), Some(inputs), Ok(tree)) => Some(Self::result_key("ctest", &[
                ("inputs".into(), inputs.clone()), ("tree".into(), tree), ("arguments".into(), args.join(" ").replace(&t.dir.display().to_string(), "<build>")),
            ], common, exe)),
            _ => None,
        };
        if let Some((key, _)) = &keyed && self.reused(key) {
            self.pass(&phase, from, 0.0, Some((0, 1)));
            return;
        }
        if let Some(cpu) = self.job(&phase, &self.log(&phase), &mut cmd) {
            if let (Some((key, fields)), Some(exe)) = (keyed, exe) && !self.skip_build {
                self.keep(t, exe, key, fields, true);
            }
            self.pass(&phase, from, cpu, Some((1, 0)));
        }
    }

    /// Runs `golden <command> --passed=<file> <names>` for what can't be reused,
    /// keeping a pass for each name it passed.
    fn checks(&self, t: &Tree, phase: &str, command: &str, select: &str, all: Vec<(String, String, Vec<(String, String)>)>, keyed_exe: bool) {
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
            let dir = t.dir.display().to_string();
            let selected = format!("{select}{}", run.join(","));
            let mut cmd = self.tool(&[command, "--no-build", &selected, &format!("--passed={}", passed_file.display()), &dir]);
            let ran = self.job(phase, &self.log(phase), &mut cmd);
            let passed = std::fs::read_to_string(&passed_file).unwrap_or_default();
            let passed: std::collections::BTreeSet<&str> = passed.lines().collect();
            for (name, key, fields) in keyed {
                if keyed_exe && passed.contains(name.as_str()) && let Some((_, exe)) = fields.iter().find(|(n, _)| n == "executable") {
                    let exe = exe.clone();
                    self.keep(t, &exe, key, fields, false);
                }
            }
            let Some(c) = ran else { return };
            cpu = c;
        }
        self.pass(phase, from, cpu, Some((run.len(), reused)));
    }

    fn sessions(&self, t: &Tree, common: &[(String, String)], exe: Option<&str>) -> Result<(), String> {
        let (keyed_exe, exe) = (exe.is_some(), exe.unwrap_or("none"));
        let recorded = verify::load(&self.repo)?;
        let chosen = |name: &str| !t.subset || SANITIZER_SESSIONS.contains(&name);
        let lines = |l: &[String]| crate::save::sha256(l.join("\n").as_bytes());
        let mut all = Vec::new();
        for s in sessions::load(&self.repo)?.iter().filter(|s| chosen(&s.name)) {
            let own = [("session".into(), format!("sp/{}", s.name)), ("definition".into(), key::session_key(s, &self.repo)?),
                ("expected".into(), lines(&recorded.sp.get(&s.name).ok_or_else(|| format!("sp/{}: not in {}", s.name, verify::FILE))?.lines))];
            let (k, f) = Self::result_key("session", &own, common, exe);
            all.push((format!("sp/{}", s.name), k, f));
        }
        for s in mp::load(&self.repo)?.iter().filter(|s| chosen(&s.name)) {
            let own = [("session".into(), format!("mp/{}", s.name)), ("definition".into(), key::mp_session_key(s, &self.repo)?),
                ("expected".into(), lines(&recorded.mp.get(&s.name).ok_or_else(|| format!("mp/{}: not in {}", s.name, verify::FILE))?.lines))];
            let (k, f) = Self::result_key("session", &own, common, exe);
            all.push((format!("mp/{}", s.name), k, f));
        }
        self.checks(t, &t.sessions_phase(), "verify", "--sessions=", all, keyed_exe);
        Ok(())
    }

    fn round_trips(&self, t: &Tree, common: &[(String, String)], exe: Option<&str>) -> Result<(), String> {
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
        self.checks(t, &format!("{} save round trip", t.label), "roundtrip", "--saves=", all, keyed_exe);
        Ok(())
    }

    /// A tree's tests, side by side, once it is built.
    fn test(&self, t: &Tree) {
        let (common, exe) = match self.keys(t) {
            Ok(k) => k,
            Err(e) => {
                self.fail(&format!("{} keys", t.label), &e, None);
                return;
            }
        };
        if exe.is_none() {
            println!("{}: the build keeps no record of what {} was linked from, so nothing of it is reused", t.label, check::ON);
        }
        std::thread::scope(|scope| {
            scope.spawn(|| self.ctest(t, &common, exe.as_deref()));
            let sessions = scope.spawn(|| self.sessions(t, &common, exe.as_deref()));
            if t.roundtrip && let Err(e) = self.round_trips(t, &common, exe.as_deref()) {
                self.fail(&format!("{} save round trip", t.label), &e, None);
            }
            if let Err(e) = sessions.join().expect("the sessions' phase doesn't panic") {
                self.fail(&t.sessions_phase(), &e, None);
            }
        });
    }
}
fn gcc_supports_asan_ubsan() -> bool {
    let out = std::env::temp_dir().join(format!("civ3-gcc-ubsan-check-{}", std::process::id()));
    let Ok(mut child) = Command::new("gcc")
        .args(["-x", "c", "-fsanitize=address,undefined", "-", "-o"])
        .arg(&out)
        .stdin(Stdio::piped())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .spawn()
    else {
        return false;
    };
    if let Some(mut stdin) = child.stdin.take() {
        let _ = stdin.write_all(b"int main(void) { return 0; }\n");
    }
    let ok = child.wait().is_ok_and(|s| s.success());
    let _ = std::fs::remove_file(&out);
    ok
}

struct GateArgs {
    skip_build: bool,
    full: bool,
    fresh: bool,
    gcc: PathBuf,
    clang: PathBuf,
}

fn parse_args(args: &[String]) -> Result<GateArgs, &'static str> {
    let (mut skip_build, mut full, mut fresh) = (false, false, false);
    let mut dirs = Vec::new();
    for a in args {
        match a.as_str() {
            "--no-build" => skip_build = true,
            "--full" => full = true,
            "--fresh" => fresh = true,
            _ if a.starts_with('-') => return Err(USAGE),
            _ => dirs.push(a.as_str()),
        }
    }
    let (gcc, clang) = match dirs.as_slice() {
        [] => (absolute("build"), absolute("build-clang")),
        [gcc, clang] => (absolute(gcc), absolute(clang)),
        _ => return Err(USAGE),
    };
    if gcc == clang {
        return Err("the GCC and Clang builds must be in separate directories");
    }
    Ok(GateArgs { skip_build, full, fresh, gcc, clang })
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
    let mut trees = vec![
        Tree::regular(&opts.gcc, "gcc", "g++", "GNU"),
        Tree::regular(&opts.clang, "clang", "clang++", "Clang"),
        Tree::sanitized(sibling_build(&opts.clang, "address-undefined"), "clang", "clang++", "Clang", "address-undefined", !opts.full),
    ];
    if cfg!(target_os = "linux") {
        trees.push(Tree::sanitized(sibling_build(&opts.clang, "memory"), "clang", "clang++", "Clang", "memory", !opts.full));
    }
    if opts.full {
        let dir = sibling_build(&opts.gcc, "address-undefined");
        if dir.join("CMakeCache.txt").is_file() || gcc_supports_asan_ubsan() {
            trees.push(Tree::sanitized(dir, "gcc", "g++", "GNU", "address-undefined", false));
        } else {
            println!("g++ address-undefined: SKIP (gcc cannot link -fsanitize=address,undefined; install libubsan to enable)");
        }
    }
    let writes: Vec<&Path> = trees.iter().map(|t| t.dir.as_path()).collect();
    let lock = heavy::acquire(if opts.full { "golden gate --full" } else { "golden gate" }, &writes);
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
        repo: repo.clone(),
        start,
        work: work.0.clone(),
        tool,
        jobs: heavy::jobs(),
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
        for t in &trees {
            let gate = &gate;
            scope.spawn(move || {
                if gate.build(t) {
                    gate.test(t);
                }
            });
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
    r.describe(&repo, opts.full);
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

/// Keeps the passes of the run whose keys still hold: each tree's executable as
/// it was when its checks began, and for the ctests, the inputs too.
fn keep_passes(gate: &Gate, inputs_held: bool) {
    let pending = std::mem::take(&mut *gate.pending.lock().unwrap());
    let mut now: std::collections::BTreeMap<PathBuf, Option<String>> = std::collections::BTreeMap::new();
    let mut kept = 0;
    for p in pending {
        if p.inputs && !inputs_held {
            continue;
        }
        if let Some((dir, exe)) = &p.executable {
            let current = now.entry(dir.clone()).or_insert_with(|| {
                let mut hashes = reuse::FileHashes::load(dir.join("civ3-gate-hashes.txt"));
                let key = reuse::executable(dir, &gate.repo, check::ON, &mut hashes).ok().flatten().map(|(k, _)| k);
                hashes.save();
                key
            });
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
        assert!(!a.skip_build && !a.full && !a.fresh);
        assert!(parse_args(&["--fresh".into()]).unwrap().fresh);
        assert!(a.gcc.ends_with("build") && a.clang.ends_with("build-clang"));

        let b = parse_args(&["--full".into(), "--no-build".into(), "g".into(), "c".into()]).unwrap();
        assert!(b.skip_build && b.full);
        assert!(b.gcc.ends_with("g") && b.clang.ends_with("c"));

        assert!(parse_args(&["--bogus".into()]).is_err());
        assert!(parse_args(&["only-one".into()]).is_err());
        assert!(parse_args(&["same".into(), "same".into()]).is_err());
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

    #[test]
    fn sibling_build_appends_suffix() {
        assert_eq!(sibling_build(Path::new("/tmp/build-clang"), "memory"), PathBuf::from("/tmp/build-clang-memory"));
        assert_eq!(sibling_build(Path::new("/tmp/build"), "address-undefined"), PathBuf::from("/tmp/build-address-undefined"));
    }

    #[test]
    fn sanitizer_sessions_exist() {
        let repo = repo_root();
        let names: Vec<String> = SANITIZER_SESSIONS.iter().map(|s| (*s).to_owned()).collect();
        verify::preflight(&repo, false, false, &Some(names)).unwrap();
    }
}
