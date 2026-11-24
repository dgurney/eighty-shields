//! The gate that uses committed expectations (#467).

use crate::{absolute, check, heavy, repo_root, roundtrip_build, verify, verify_build};
use std::path::Path;
use std::process::Command;
use std::time::Instant;

const USAGE: &str = "usage: golden gate [--no-build] [<GCC build dir> <Clang build dir>]";

fn run(cmd: &mut Command) -> Result<(), String> {
    let status = cmd.status().map_err(|e| format!("starting {cmd:?}: {e}"))?;
    if status.success() {
        Ok(())
    } else {
        Err(format!("{cmd:?}: {status}"))
    }
}

fn phase(name: &str, f: impl FnOnce() -> Result<(), String>) -> Result<(), String> {
    heavy::stop_if_draining(name);
    let start = Instant::now();
    let result = f();
    let status = if result.is_ok() { "PASS" } else { "FAIL" };
    println!("{name}: {status} in {:.1}s", start.elapsed().as_secs_f64());
    result
}

fn check_build(repo: &Path, build: &Path, cc: &str, cxx: &str, compiler_id: &str, build_first: bool) -> Result<(), String> {
    let configured = build.join("CMakeCache.txt").is_file();
    if configured {
        let source = check::cached(build, "CMAKE_HOME_DIRECTORY");
        let canonical_source = source.as_deref().and_then(|p| Path::new(p).canonicalize().ok());
        if canonical_source.as_deref() != Some(repo) {
            return Err(format!("{} was configured from {}, expected {}", build.display(),
                source.as_deref().unwrap_or("an unknown source tree"), repo.display()));
        }
    }
    if build_first {
        phase(&format!("{cxx} build"), || {
            if !configured {
                let game = std::env::var_os("CIV3_DIR").map_or_else(|| repo.join("game_gog"), Into::into);
                run(Command::new("cmake")
                    .arg("-S").arg(repo).arg("-B").arg(build)
                    .args(["-G", "Ninja", "-DCMAKE_BUILD_TYPE=RelWithDebInfo"])
                    .arg(format!("-DCIV3_DIR={}", game.display()))
                    .arg(format!("-DCMAKE_C_COMPILER={cc}"))
                    .arg(format!("-DCMAKE_CXX_COMPILER={cxx}")))?;
            }
            run(Command::new("cmake").arg("--build").arg(build).arg("--parallel").arg(heavy::jobs().to_string()))
        })?;
    }
    let id = check::cached(build, "CIV3_CXX_COMPILER_ID");
    if id.as_deref() != Some(compiler_id) && !(compiler_id == "Clang" && id.as_deref() == Some("AppleClang")) {
        return Err(format!("{}: expected compiler {compiler_id}, found {}", build.display(), id.as_deref().unwrap_or("no compiler ID")));
    }
    phase(&format!("{cxx} ctest"), || {
        run(Command::new("ctest")
            .arg("--test-dir").arg(build).args(["--output-on-failure", "--no-tests=error", "-LE", "^original_reference$"]))
    })?;
    phase(&format!("{cxx} session hashes"), || {
        if verify_build(build, false, false, &None, repo)? { Ok(()) } else { Err("session hashes differ".into()) }
    })?;
    phase(&format!("{cxx} save round trip"), || {
        if roundtrip_build(build, &None, None, false, repo)? { Ok(()) } else { Err("save round trips differ".into()) }
    })
}

pub fn command(args: &[String]) -> i32 {
    let (skip_build, dirs) = match args {
        [flag, rest @ ..] if flag == "--no-build" => (true, rest),
        dirs => (false, dirs),
    };
    let (gcc, clang) = match dirs {
        [] => (absolute("build"), absolute("build-clang")),
        [gcc, clang] if !gcc.starts_with('-') && !clang.starts_with('-') => (absolute(gcc), absolute(clang)),
        _ => crate::die(USAGE),
    };
    if gcc == clang {
        crate::die("the GCC and Clang builds must be in separate directories");
    }
    let repo = repo_root().canonicalize().unwrap_or_else(|e| crate::die(&format!("source tree: {e}")));
    let lock = heavy::acquire("golden gate", &[&gcc, &clang]);
    let start = Instant::now();
    let result = (|| {
        verify::preflight(&repo, false, false, &None)?;
        for (build, cc, cxx, compiler_id) in [(&gcc, "gcc", "g++", "GNU"), (&clang, "clang", "clang++", "Clang")] {
            if let Some(value) = check::cached(build, "CIV3_OVERRIDES") && value != "ON" {
                return Err(format!("{} does not use the hand-written game", build.display()));
            }
            check_build(&repo, build, cc, cxx, compiler_id, !skip_build)?;
        }
        Ok(())
    })();
    heavy::release(lock);
    let elapsed = start.elapsed().as_secs_f64();
    match result {
        Ok(()) => {
            println!("PASS in {elapsed:.1}s");
            0
        }
        Err(e) => {
            eprintln!("FAIL in {elapsed:.1}s: {e}");
            1
        }
    }
}
