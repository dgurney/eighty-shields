//! The key of a session's logs in the stack audit (`golden audit`, src/audit.rs): a
//! hash of everything they depend on, so that the audit, which takes long, can take
//! them from an earlier run whose key was the same.
//!
//! The results depend on the game the build plays and on what plays and hashes it:
//! - the build's executable without its debug information (and build ID, which hashes
//!   that information too), which a change to code that the build does not compile
//!   leaves as it was;
//! - the install: its executables, and the size and time of every other file;
//! - the mode, a string: the audits' poison options;
//! - how the audit plays and keeps them, by VERSION;
//! - the shared libraries the executable loads (SDL and FreeType draw what the memory
//!   hashes see, libm computes) and the CPU's features, which pick their code;
//! - the session's own definition and the files it names.

use crate::save::sha256;
use crate::sessions::Session;
use std::path::Path;
use std::process::Command;

fn file_hash(path: &Path) -> Result<String, String> {
    std::fs::read(path).map(|d| sha256(&d)).map_err(|e| format!("{}: {e}", path.display()))
}

fn output(cmd: &mut Command) -> Option<String> {
    let out = cmd.output().ok()?;
    out.status.success().then(|| String::from_utf8_lossy(&out.stdout).into_owned())
}

/// The executable's hash without its debug information.
fn code_hash(exe: &Path, work: &Path) -> Result<String, String> {
    let stripped = work.join("stripped-for-key");
    let ok = Command::new("objcopy")
        .args(["--strip-debug", "--remove-section=.note.gnu.build-id"])
        .arg(exe)
        .arg(&stripped)
        .status()
        .is_ok_and(|s| s.success())
        // macOS: the debug information is in the objects, the symbols that point
        // there in the executable.
        || Command::new("strip").arg("-S").arg("-o").arg(&stripped).arg(exe).status().is_ok_and(|s| s.success());
    if !ok {
        return Err(format!("cannot strip {}", exe.display()));
    }
    let hash = file_hash(&stripped);
    let _ = std::fs::remove_file(&stripped);
    hash
}

fn libraries(exe: &Path) -> Vec<String> {
    let mut found: Vec<String> = Vec::new();
    if let Some(ldd) = output(Command::new("ldd").arg(exe)) {
        for line in ldd.lines() {
            let path = line.split("=>").nth(1).unwrap_or(line).split_whitespace().next().unwrap_or("");
            if path.starts_with('/') {
                found.push(path.to_owned());
            }
        }
    } else if let Some(otool) = output(Command::new("otool").arg("-L").arg(exe)) {
        found.extend(otool.lines().skip(1).filter_map(|l| l.split_whitespace().next()).filter(|p| p.starts_with('/')).map(str::to_owned));
    }
    found.sort();
    found.dedup();
    found
}

fn cpu_features() -> String {
    if let Ok(info) = std::fs::read_to_string("/proc/cpuinfo") {
        return info.lines().find(|l| l.starts_with("flags") || l.starts_with("Features")).unwrap_or("").trim().to_owned();
    }
    output(Command::new("sysctl").args(["-n", "machdep.cpu.brand_string", "hw.optional"])).unwrap_or_default()
}

fn walk(dir: &Path, root: &Path, lines: &mut Vec<String>) -> Result<(), String> {
    let mut entries: Vec<_> = std::fs::read_dir(dir).map_err(|e| format!("{}: {e}", dir.display()))?.flatten().map(|e| e.path()).collect();
    entries.sort();
    for p in entries {
        let md = std::fs::metadata(&p).map_err(|e| format!("{}: {e}", p.display()))?;
        if md.is_dir() {
            walk(&p, root, lines)?;
            continue;
        }
        let rel = p.strip_prefix(root).unwrap().display().to_string();
        let lower = rel.to_lowercase();
        if lower.ends_with(".exe") || lower.ends_with(".dll") {
            lines.push(format!("install {rel} {}", file_hash(&p)?));
        } else {
            let modified = md.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map_or(0, |d| d.as_nanos());
            lines.push(format!("install {rel} {} {modified}", md.len()));
        }
    }
    Ok(())
}

/// What the audit's code does to a session's results beyond what play.rs and save.rs
/// do (which each session's key hashes): bumped by hand when it changes them, so that
/// an edit elsewhere in the tool keeps the logs.
const VERSION: &str = "audit session 3";

/// A key per session, from its line of `golden list` (its name, the files its results
/// depend on, its definition), as (name, key), in their order.
pub fn sessions(build: &Path, install: &Path, mode: &str, sessions: &[&Session], repo: &Path, work: &Path) -> Result<Vec<(String, String)>, String> {
    let exe = build.join("Civ3Remaster");
    let mut common = vec![VERSION.to_owned(), format!("mode={mode}"), format!("code {}", code_hash(&exe, work)?)];
    walk(install, install, &mut common)?;
    for lib in libraries(&exe) {
        common.push(format!("library {lib} {}", file_hash(Path::new(&lib))?));
    }
    common.push(format!("cpu {}", cpu_features()));
    let mut keys = Vec::new();
    for s in sessions {
        let mut lines = common.clone();
        lines.extend(definition_lines(s, repo)?);
        keys.push((s.name.clone(), sha256(lines.join("\n").as_bytes())));
    }
    Ok(keys)
}

/// The key's lines of the session's own: its line of `golden list` and the files it
/// names.
fn definition_lines(s: &Session, repo: &Path) -> Result<Vec<String>, String> {
    let line = s.list_line();
    let mut lines = vec![format!("session {line}")];
    for f in line.split('\t').nth(1).unwrap_or_default().split_whitespace() {
        lines.push(format!("file {f} {}", file_hash(&repo.join(f))?));
    }
    Ok(lines)
}

/// The part of a session's key that the repository alone gives (its definition and the
/// files it names), which needs no build: what the generated data files made from the
/// sessions record of each (recomp sealed, #398), so that a session changed since
/// shows as one they are stale for.
pub fn definition(s: &Session, repo: &Path) -> Result<String, String> {
    Ok(sha256(definition_lines(s, repo)?.join("\n").as_bytes()))
}

/// The staleness key of a single-player session for `tools/tests/golden-hashes.txt`
/// (#458): hashes only the session's own expanded definition and its referenced save
/// and seed files, not `play.rs`/`save.rs`, so unrelated tooling changes or step 5's
/// cleanup never invalidate recorded expected hashes.
pub fn session_key(s: &Session, repo: &Path) -> Result<String, String> {
    let mut lines = vec![format!("sp\t{}\t{}", s.name, s.hashes)];
    for (k, v) in &s.args {
        lines.push(format!("arg\t{k}={v}"));
    }
    for f in [&s.save, &s.seed].into_iter().flatten() {
        lines.push(format!("file\t{f}\t{}", file_hash(&repo.join(f))?));
    }
    Ok(sha256(lines.join("\n").as_bytes()))
}

/// The staleness key of a multiplayer session for `tools/tests/golden-hashes.txt`
/// (#458): hashes its expanded definition and every save file it loads.
#[cfg(unix)]
pub fn mp_session_key(s: &crate::mp::Session, repo: &Path) -> Result<String, String> {
    let mut lines = vec![format!("mp\t{}\t{}", s.name, s.games)];
    for (k, v) in &s.args {
        lines.push(format!("arg\t{k}={v}"));
    }
    let mut files: Vec<&str> = s.saves.iter().map(|(_, p)| p.as_str()).collect();
    files.sort_unstable();
    files.dedup();
    for f in files {
        lines.push(format!("file\t{f}\t{}", file_hash(&repo.join(f))?));
    }
    Ok(sha256(lines.join("\n").as_bytes()))
}
