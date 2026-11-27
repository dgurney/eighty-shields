//! Staleness keys for recorded golden-session expectations (`tools/tests/golden-hashes.txt`).

use crate::save::sha256;
use crate::sessions::Session;
use std::path::Path;

fn file_hash(path: &Path) -> Result<String, String> {
    std::fs::read(path).map(|d| sha256(&d)).map_err(|e| format!("{}: {e}", path.display()))
}

/// The staleness key of a single-player session for `tools/tests/golden-hashes.txt`
/// (#458): hashes only the session's own expanded definition and its referenced save
/// and seed files.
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
