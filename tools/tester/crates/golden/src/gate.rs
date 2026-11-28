//! Gate runner that verifies builds against committed expectations.

use crate::{absolute, check, heavy, receipt, repo_root, roundtrip_build, verify, verify_build};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::Instant;

const USAGE: &str = "usage: golden gate [--no-build] [--full] [<GCC build dir> <Clang build dir>]";

/// Curated per-push session subset for sanitizer builds: 9 SP and 5 MP sessions
/// (`newgame` and `scenario` select both SP and MP) covering gameplay, UI,
/// map generation, saves, FFmpeg video, teleports, and ENet multiplayer.
/// `--full` runs all 133 SP and 35 MP sessions under each sanitizer.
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

fn run(cmd: &mut Command) -> Result<(), String> {
    let status = cmd.status().map_err(|e| format!("starting {cmd:?}: {e}"))?;
    if status.success() {
        Ok(())
    } else {
        Err(format!("{cmd:?}: {status}"))
    }
}

fn phase(name: &str, times: &mut Vec<(String, String)>, f: impl FnOnce() -> Result<(), String>) -> Result<(), String> {
    heavy::stop_if_draining(name);
    let start = Instant::now();
    let result = f();
    let secs = start.elapsed().as_secs_f64();
    let status = if result.is_ok() { "PASS" } else { "FAIL" };
    println!("{name}: {status} in {secs:.1}s");
    if result.is_ok() {
        times.push((format!("phase {name}"), format!("{secs:.1}s")));
    }
    result
}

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

fn check_build(
    repo: &Path,
    build: &Path,
    cc: &str,
    cxx: &str,
    compiler_id: &str,
    build_first: bool,
    times: &mut Vec<(String, String)>,
) -> Result<(), String> {
    let configured = check_repo(repo, build)?;
    if configured {
        check_sanitizer_setting(build, "none")?;
    }
    if build_first {
        phase(&format!("{cxx} build"), times, || {
            if !configured {
                run(Command::new("cmake")
                    .arg("-S").arg(repo).arg("-B").arg(build)
                    .args(["-G", "Ninja", "-DCMAKE_BUILD_TYPE=RelWithDebInfo"])
                    .arg(format!("-DCMAKE_C_COMPILER={cc}"))
                    .arg(format!("-DCMAKE_CXX_COMPILER={cxx}")))?;
            }
            run(Command::new("cmake").arg("--build").arg(build).arg("--parallel").arg(heavy::jobs().to_string()))
        })?;
    }
    check_compiler(build, compiler_id)?;
    check_sanitizer_setting(build, "none")?;
    phase(&format!("{cxx} ctest"), times, || {
        run(Command::new("ctest")
            .arg("--test-dir").arg(build)
            .args(["--output-on-failure", "--no-tests=error", "--parallel"])
            .arg(heavy::jobs().to_string()))
    })?;
    phase(&format!("{cxx} session hashes"), times, || {
        if verify_build(build, false, false, &None, repo)? { Ok(()) } else { Err("session hashes differ".into()) }
    })?;
    phase(&format!("{cxx} save round trip"), times, || {
        if roundtrip_build(build, &None, None, false, repo)? { Ok(()) } else { Err("save round trips differ".into()) }
    })
}

fn check_sanitizer_build(
    repo: &Path,
    build: &Path,
    cc: &str,
    cxx: &str,
    compiler_id: &str,
    sanitizer: &str,
    build_first: bool,
    sessions: &Option<Vec<String>>,
    times: &mut Vec<(String, String)>,
) -> Result<(), String> {
    let label = format!("{cxx} {sanitizer}");
    let configured = check_repo(repo, build)?;
    if configured {
        check_sanitizer_setting(build, sanitizer)?;
    }
    if build_first {
        phase(&format!("{label} build"), times, || {
            if !configured {
                run(Command::new("cmake")
                    .arg("-S").arg(repo).arg("-B").arg(build)
                    .args([
                        "-G", "Ninja",
                        "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
                        "-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O1 -g1 -DNDEBUG",
                        "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O1 -g1 -DNDEBUG",
                    ])
                    .arg(format!("-DCMAKE_C_COMPILER={cc}"))
                    .arg(format!("-DCMAKE_CXX_COMPILER={cxx}"))
                    .arg(format!("-DCIV3_SANITIZER={sanitizer}")))?;
            }
            run(Command::new("cmake").arg("--build").arg(build).arg("--parallel").arg(heavy::jobs().to_string()))
        })?;
    }
    check_compiler(build, compiler_id)?;
    check_sanitizer_setting(build, sanitizer)?;
    phase(&format!("{label} ctest"), times, || {
        let mut cmd = Command::new("ctest");
        cmd.arg("--test-dir").arg(build)
            // Regular GCC and Clang phases already run json_ban; under MSan
            // instrumented std::regex over the repo takes minutes while
            // json_ban_self still exercises the checker binary under sanitizers.
            .args(["--output-on-failure", "--no-tests=error", "-E", "^json_ban$", "--parallel"])
            .arg(heavy::jobs().to_string());
        if sanitizer == "address-undefined" {
            cmd.env("UBSAN_OPTIONS", "print_stacktrace=1:halt_on_error=1");
        }
        run(&mut cmd)
    })?;
    let scope = if sessions.is_some() { "session subset" } else { "session hashes" };
    phase(&format!("{label} {scope}"), times, || {
        if verify_build(build, false, false, sessions, repo)? {
            Ok(())
        } else {
            Err("session hashes differ".into())
        }
    })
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
    gcc: PathBuf,
    clang: PathBuf,
}

fn parse_args(args: &[String]) -> Result<GateArgs, &'static str> {
    let (mut skip_build, mut full) = (false, false);
    let mut dirs = Vec::new();
    for a in args {
        match a.as_str() {
            "--no-build" => skip_build = true,
            "--full" => full = true,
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
    Ok(GateArgs { skip_build, full, gcc, clang })
}

pub fn command(args: &[String]) -> i32 {
    let opts = parse_args(args).unwrap_or_else(|e| crate::die(e));
    let repo = repo_root().canonicalize().unwrap_or_else(|e| crate::die(&format!("source tree: {e}")));
    let clang_asan = sibling_build(&opts.clang, "address-undefined");
    let clang_msan = cfg!(target_os = "linux").then(|| sibling_build(&opts.clang, "memory"));
    let gcc_asan_dir = sibling_build(&opts.gcc, "address-undefined");
    let gcc_asan = if opts.full && (gcc_asan_dir.join("CMakeCache.txt").is_file() || gcc_supports_asan_ubsan()) {
        Some(gcc_asan_dir)
    } else {
        None
    };

    let mut writes: Vec<&Path> = vec![opts.gcc.as_path(), opts.clang.as_path(), clang_asan.as_path()];
    if let Some(p) = clang_msan.as_deref() {
        writes.push(p);
    }
    if let Some(p) = gcc_asan.as_deref() {
        writes.push(p);
    }

    let sanitizer_sessions = if opts.full {
        None
    } else {
        Some(SANITIZER_SESSIONS.iter().map(|s| (*s).to_owned()).collect())
    };

    let lock = heavy::acquire(if opts.full { "golden gate --full" } else { "golden gate" }, &writes);
    let start = Instant::now();
    let mut times = Vec::new();
    let start_key = receipt::key(&repo);
    let result: Result<(), String> = (|| {
        verify::preflight(&repo, false, false, &None)?;
        phase("tooling unit tests", &mut times, || {
            run(Command::new("cargo")
                .args(["test", "--workspace", "--release", "--locked", "--manifest-path"])
                .arg(repo.join("tools/tester/Cargo.toml")))
        })?;
        for (build, cc, cxx, compiler_id) in [(&opts.gcc, "gcc", "g++", "GNU"), (&opts.clang, "clang", "clang++", "Clang")] {
            check_build(&repo, build, cc, cxx, compiler_id, !opts.skip_build, &mut times)?;
        }
        check_sanitizer_build(&repo, &clang_asan, "clang", "clang++", "Clang", "address-undefined", !opts.skip_build, &sanitizer_sessions, &mut times)?;
        if let Some(msan) = clang_msan.as_deref() {
            check_sanitizer_build(&repo, msan, "clang", "clang++", "Clang", "memory", !opts.skip_build, &sanitizer_sessions, &mut times)?;
        }
        if opts.full {
            if let Some(dir) = gcc_asan.as_deref() {
                check_sanitizer_build(&repo, dir, "gcc", "g++", "GNU", "address-undefined", !opts.skip_build, &None, &mut times)?;
            } else {
                println!("g++ address-undefined: SKIP (gcc cannot link -fsanitize=address,undefined; install libubsan to enable)");
            }
        }
        Ok(())
    })();
    heavy::release(lock);
    let elapsed = start.elapsed().as_secs_f64();
    match result {
        Ok(()) => {
            if opts.skip_build {
                eprintln!("no gate receipt: --no-build skipped compiling");
                println!("PARTIAL in {elapsed:.1}s");
                return 3;
            }
            let start_key = match start_key {
                Ok(k) => k,
                Err(e) => {
                    eprintln!("no gate receipt: {e}");
                    println!("PARTIAL in {elapsed:.1}s");
                    return 3;
                }
            };
            let end_key = match receipt::key(&repo) {
                Ok(k) => k,
                Err(e) => {
                    eprintln!("no gate receipt: {e}");
                    println!("PARTIAL in {elapsed:.1}s");
                    return 3;
                }
            };
            if let Some(why) = receipt::changed(&start_key, &end_key) {
                eprintln!("no gate receipt: {why}");
                println!("PARTIAL in {elapsed:.1}s");
                return 3;
            }
            let mut r = receipt::Receipt::new("gate", &end_key);
            r.describe(&repo, opts.full);
            for (k, v) in times {
                r.add(&k, v);
            }
            match r.write(&receipt::dir(), None) {
                Ok(path) => eprintln!("receipt: {}", path.display()),
                Err(e) => eprintln!("no gate receipt: {}: {e}", receipt::dir().display()),
            }
            println!("PASS in {elapsed:.1}s");
            0
        }
        Err(e) => {
            eprintln!("FAIL in {elapsed:.1}s: {e}");
            1
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parse_args_flags_and_dirs() {
        let a = parse_args(&[]).unwrap();
        assert!(!a.skip_build && !a.full);
        assert!(a.gcc.ends_with("build") && a.clang.ends_with("build-clang"));

        let b = parse_args(&["--full".into(), "--no-build".into(), "g".into(), "c".into()]).unwrap();
        assert!(b.skip_build && b.full);
        assert!(b.gcc.ends_with("g") && b.clang.ends_with("c"));

        assert!(parse_args(&["--bogus".into()]).is_err());
        assert!(parse_args(&["only-one".into()]).is_err());
        assert!(parse_args(&["same".into(), "same".into()]).is_err());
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
