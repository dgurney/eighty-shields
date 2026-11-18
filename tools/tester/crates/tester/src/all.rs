//! `civ3-tester all`: the whole suite, from this program's own tree, with nothing kept
//! between runs: the differential tests, the self-check, the game's two builds, their
//! unit tests and the golden master, side by side under the machine's lock. One line per
//! phase as it ends, then one verdict.

use civ3_golden::heavy;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::Mutex;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::Instant;

pub const USAGE: &str = "usage: civ3-tester all --scratch DIR [--game DIR] [--cxx COMPILER] [--fresh-ffmpeg] [--dependencies DIR] [--keep] [--skip PHASE,...]
  DIR/civ3-all holds everything the run makes and is emptied first; it goes at the end
  but for the logs, unless --keep. Phases: differential, selfcheck, configure, build,
  ctest, golden, unit. FFmpeg's pinned libraries come from the user's cache, where any build
  keeps them (cmake/FFmpeg.cmake), unless --fresh-ffmpeg: its download takes longer
  than the rest of a build, and nothing of this repository goes into them.";

const PHASES: &[&str] = &["differential", "selfcheck", "configure", "build", "ctest", "golden", "unit"];

fn check_skips(skip: &[String]) -> Result<(), String> {
    for (k, name) in skip.iter().enumerate() {
        if !PHASES.contains(&name.as_str()) {
            return Err(format!("unknown phase {name}"));
        }
        if skip[..k].contains(name) {
            return Err(format!("phase {name} is skipped twice"));
        }
    }
    Ok(())
}

struct Outcome {
    name: &'static str,
    pid: u32,
    wall: f64,
    cpu: f64,
    ok: bool,
    /// Not started, or stopped, because the heavy runs drain (`golden stop`).
    drained: bool,
    log: PathBuf,
    started: f64,
    usage: libc::rusage,
}

/// Runs a command with its output in a log; its wall and CPU time, its children's too.
/// None starts while the heavy runs drain.
fn run(name: &'static str, mut cmd: Command, logs: &Path, epoch: Instant) -> Outcome {
    let log = logs.join(format!("{name}.log"));
    if heavy::draining().is_some() {
        println!("{name:<14} not started: the heavy runs are draining");
        let started = epoch.elapsed().as_secs_f64();
        return Outcome { name, pid: 0, wall: 0.0, cpu: 0.0, ok: false, drained: true, log, started, usage: unsafe { std::mem::zeroed() } };
    }
    let file = std::fs::File::create(&log).unwrap_or_else(|e| panic!("{}: {e}", log.display()));
    let start = Instant::now();
    let started = start.duration_since(epoch).as_secs_f64();
    cmd.stdin(Stdio::null()).stdout(file.try_clone().expect("the log again")).stderr(file);
    let child = cmd.spawn();
    let pid = child.as_ref().map_or(0, |c| c.id());
    let mut usage = unsafe { std::mem::zeroed::<libc::rusage>() };
    let (ok, drained, cpu) = match child {
        Ok(child) => unsafe {
            let mut status = 0;
            let seconds = |t: libc::timeval| t.tv_sec as f64 + t.tv_usec as f64 * 1e-6;
            let waited = loop {
                let waited = libc::wait4(child.id() as i32, &mut status, 0, &mut usage);
                if waited >= 0 || std::io::Error::last_os_error().raw_os_error() != Some(libc::EINTR) {
                    break waited;
                }
            };
            let code = (waited > 0 && libc::WIFEXITED(status)).then(|| libc::WEXITSTATUS(status));
            (code == Some(0), code == Some(heavy::DRAINED), seconds(usage.ru_utime) + seconds(usage.ru_stime))
        },
        Err(e) => {
            eprintln!("{name}: {e}");
            (false, false, 0.0)
        }
    };
    let o = Outcome { name, pid, wall: start.elapsed().as_secs_f64(), cpu, ok, drained, log, started, usage };
    let verdict = if o.ok { "ok".to_owned() } else if o.drained { format!("drained, see {}", o.log.display()) } else { format!("FAILED, see {}", o.log.display()) };
    println!("{:<14}{:>8.1} s wall {:>8.0} CPU-s  {verdict}", o.name, o.wall, o.cpu);
    o
}

struct Options {
    scratch: PathBuf,
    game: PathBuf,
    cxx: String,
    keep: bool,
    fresh_ffmpeg: bool,
    skip: Vec<String>,
    dependencies: Option<PathBuf>,
}

fn parse(argv: &[String], root: &Path) -> Options {
    let die = |msg: &str| -> ! {
        eprintln!("{msg}\n{USAGE}");
        std::process::exit(2)
    };
    let mut o = Options {
        scratch: PathBuf::new(),
        game: std::env::var_os("CIV3_DIR").map_or_else(|| root.join("game_gog"), PathBuf::from),
        cxx: std::env::var("CXX").ok().filter(|c| !c.is_empty()).unwrap_or_else(default_compiler),
        keep: false,
        fresh_ffmpeg: false,
        skip: Vec::new(),
        dependencies: None,
    };
    let mut args = argv.iter();
    while let Some(arg) = args.next() {
        let mut value = || args.next().cloned().unwrap_or_else(|| die(&format!("{arg} needs a value")));
        match arg.as_str() {
            "--scratch" => o.scratch = value().into(),
            "--game" => o.game = value().into(),
            "--cxx" => o.cxx = value(),
            "--skip" => o.skip = value().split(',').map(str::to_owned).collect(),
            "--keep" => o.keep = true,
            "--fresh-ffmpeg" => o.fresh_ffmpeg = true,
            "--dependencies" => o.dependencies = Some(value().into()),
            other => die(&format!("unknown argument {other}")),
        }
    }
    if o.scratch.as_os_str().is_empty() {
        die("--scratch is required");
    }
    check_skips(&o.skip).unwrap_or_else(|e| die(&e));
    o
}

/// Until the self-check's log says it has compiled, or it has ended.
fn wait_for_compile(log: &Path, done: &AtomicBool) {
    while !done.load(Ordering::Relaxed) && !std::fs::read_to_string(log).is_ok_and(|t| t.contains("compiled, with the planted bugs")) {
        std::thread::sleep(std::time::Duration::from_millis(200));
    }
}

/// Clang where it is: its hashes are GCC's, and it compiles the game in about half the
/// CPU time. `--cxx g++` is the check of a build with GCC.
fn default_compiler() -> String {
    let found = Command::new("clang++").arg("--version").stdout(Stdio::null()).stderr(Stdio::null()).status().is_ok_and(|s| s.success());
    if found { "clang++" } else { "c++" }.to_owned()
}

/// A compiler's name for C, beside the one for C++.
fn c_compiler(cxx: &str) -> String {
    if cxx.contains("clang") { cxx.replace("clang++", "clang") } else { cxx.replace("g++", "gcc").replace("c++", "cc") }
}

pub fn main(argv: &[String], root: &Path) -> i32 {
    let o = parse(argv, root);
    let lock = heavy::acquire(&format!("civ3-tester all in {}", root.display()), &[&o.scratch]);
    let start = Instant::now();
    // Not the scratch directory itself: the user's to name, and it may hold the rest
    // of what they keep there.
    let dir = std::path::absolute(&o.scratch).expect("a directory").join("civ3-all");
    let _ = std::fs::remove_dir_all(&dir);
    let logs = dir.join("logs");
    std::fs::create_dir_all(&logs).unwrap_or_else(|e| panic!("{}: {e}", logs.display()));
    let build = dir.join("game");
    let exe = std::env::current_exe().expect("this program");
    let skipped = |name: &str| o.skip.iter().any(|s| s == name);
    let outcomes = Mutex::new(Vec::new());
    let note = |outcome: Outcome| outcomes.lock().unwrap().push(outcome);
    // Nothing kept from one run to the next, and nothing from another tool's cache.
    let tester = |name: &str| {
        let mut cmd = Command::new(&exe);
        cmd.env("CCACHE_DISABLE", "1").env("CXX", &o.cxx);
        if name == "selfcheck" {
            cmd.arg("selfcheck");
        }
        cmd.arg("--game").arg(&o.game).arg("--build-dir").arg(dir.join("tester"));
        cmd
    };
    let tester_log = logs.join("selfcheck.log");
    let selfcheck_done = AtomicBool::new(false);
    std::thread::scope(|scope| {
        if !skipped("unit") {
            scope.spawn(|| {
                let mut unit = Command::new("bash");
                unit.env("CXX", &o.cxx).current_dir(root.join("tools/tester"))
                    .args(["-c", "cargo test --workspace --release --locked && python3 -B \"$1/tools/tests/verify_test.py\"", "unit"]).arg(root);
                note(run("unit", unit, &logs, start));
            });
        }
        if skipped("selfcheck") {
            selfcheck_done.store(true, Ordering::Relaxed);
        } else {
            scope.spawn(|| {
                note(run("selfcheck", tester("selfcheck"), &logs, start));
                selfcheck_done.store(true, Ordering::Relaxed);
            });
        }
        let mut built = false;
        if !skipped("configure") {
            let mut configure = Command::new("cmake");
            // Without -g: the same code as a player's RelWithDebInfo, which is what the
            // golden master judges, at less compile time and a fifth of the disk.
            configure
                .env("CCACHE_DISABLE", "1")
                .arg("-S")
                .arg(root)
                .arg("-B")
                .arg(&build)
                .args(["-G", "Ninja", "-DCMAKE_BUILD_TYPE=RelWithDebInfo", "-DCIV3_CCACHE=OFF"])
                .arg("-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG")
                .arg("-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG")
                .arg(format!("-DCIV3_DIR={}", o.game.display()))
                .arg(format!("-DRECOMP_TARGET={}", std::env::var_os("CARGO_TARGET_DIR").map(PathBuf::from)
                    .unwrap_or_else(|| exe.parent().and_then(Path::parent).expect("target/release/civ3-tester").to_owned()).display()))
                .arg(format!("-DCMAKE_CXX_COMPILER={}", o.cxx))
                .arg(format!("-DCMAKE_C_COMPILER={}", c_compiler(&o.cxx)));
            if o.fresh_ffmpeg {
                configure.arg(format!("-DCIV3_CACHE_DIR={}", dir.join("cache").display()));
            }
            if let Some(dependencies) = &o.dependencies {
                // Frozen source dependencies still get fresh objects. A verified
                // checkpoint hashes these source trees as part of its identity.
                for name in ["sdl3", "tlsf", "miniaudio", "imgui", "freetype", "glslang"] {
                    let path = dependencies.join(format!("{name}-src"));
                    if path.is_dir() {
                        configure.arg(format!("-DFETCHCONTENT_SOURCE_DIR_{}={}", name.to_uppercase(), path.display()));
                    }
                }
            }
            let configured = run("configure", configure, &logs, start);
            let ok = configured.ok;
            note(configured);
            if ok && !skipped("build") {
                let mut ninja = Command::new("ninja");
                ninja.env("CCACHE_DISABLE", "1").arg("-C").arg(&build).args(["all", civ3_golden::check::OFF]);
                let result = run("build", ninja, &logs, start);
                built = result.ok;
                note(result);
            }
        }
        // The differential tests share the self-check's build directory, so they take
        // the hand-written objects it compiled; it spends most of its time after that
        // on one worker, so the rest of the machine is theirs.
        wait_for_compile(&tester_log, &selfcheck_done);
        scope.spawn(|| {
            if !skipped("differential") {
                note(run("differential", tester("differential"), &logs, start));
            }
        });
        if built {
            if !skipped("ctest") {
                scope.spawn(|| {
                    let mut ctest = Command::new("ctest");
                    ctest.arg("--test-dir").arg(&build).args(["--output-on-failure", "-j", &heavy::jobs().to_string()]);
                    note(run("ctest", ctest, &logs, start));
                });
            }
            if !skipped("golden") {
                scope.spawn(|| {
                    let mut golden = Command::new(&exe);
                    // Its hashes go with the logs, to compare with another run's.
                    golden.env("CIV3_DIR", &o.game).env("CIV3R_GOLDEN_WORK", &dir).env("CIV3R_PREFIX_REPLAY", "0")
                        .arg("golden").arg("check").arg("--no-build").arg(format!("--keep={}", logs.join("golden").display())).arg(&build);
                    note(run("golden", golden, &logs, start));
                });
            }
        }
    });
    let mut outcomes = outcomes.into_inner().unwrap();
    outcomes.sort_by(|a, b| a.started.total_cmp(&b.started));
    let mut timeline = String::from("phase\tstart_s\tend_s\tuser_s\tsystem_s\tmax_rss_kib\tminor_faults\tmajor_faults\tblocks_in\tblocks_out\tverdict\tpid\n");
    let seconds = |t: libc::timeval| t.tv_sec as f64 + t.tv_usec as f64 * 1e-6;
    for o in &outcomes {
        use std::fmt::Write;
        let u = &o.usage;
        writeln!(timeline, "{}\t{:.3}\t{:.3}\t{:.3}\t{:.3}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", o.name, o.started, o.started + o.wall, seconds(u.ru_utime), seconds(u.ru_stime), civ3_golden::usage::peak_rss_kib(u), u.ru_minflt, u.ru_majflt, u.ru_inblock, u.ru_oublock, if o.ok { "ok" } else { "failed" }, o.pid).unwrap();
    }
    std::fs::write(logs.join("timeline.tsv"), timeline).expect("the phase resource measurements");
    let (wall, cpu) = (start.elapsed().as_secs_f64(), outcomes.iter().map(|o| o.cpu).sum::<f64>());
    let ok = PHASES.iter().all(|name| skipped(name) || outcomes.iter().any(|o| o.name == *name && o.ok));
    let drained = outcomes.iter().any(|o| o.drained);
    heavy::release(lock);
    if !o.keep {
        // The saves' worth is in their hashes once they compared the same.
        let _ = std::fs::remove_dir_all(logs.join("golden/saves-on"));
        let _ = std::fs::remove_dir_all(logs.join("golden/saves-off"));
        for entry in std::fs::read_dir(&dir).map(|d| d.flatten().map(|e| e.path()).collect::<Vec<_>>()).unwrap_or_default() {
            if entry != logs {
                let _ = std::fs::remove_dir_all(&entry);
            }
        }
    }
    if drained {
        let finished: Vec<&str> = outcomes.iter().filter(|o| o.ok).map(|o| o.name).collect();
        println!("DRAINED in {wall:.1} s wall, {cpu:.0} CPU-s, having passed {}; logs in {}", if finished.is_empty() { "no phase".to_owned() } else { finished.join(", ") }, logs.display());
        return heavy::DRAINED;
    }
    println!("{} in {wall:.1} s wall, {cpu:.0} CPU-s; logs in {}", if ok { "PASS" } else { "FAIL" }, logs.display());
    i32::from(!ok)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn skips_name_distinct_phases() {
        assert!(check_skips(&["unit".into(), "golden".into()]).is_ok());
        assert!(check_skips(&["units".into()]).is_err());
        assert!(check_skips(&["build".into(), "build".into()]).is_err());
    }
}
