//! The recompiler's output, kept for other build directories and checkouts
//! (`recomp --cache <dir>`).
//!
//! An output depends only on what the recompiler reads: its own code and data (the
//! running binary, tools/tester/data/), the files its arguments name, and its
//! options. Each output is kept by a hash of all of these, file contents rather
//! than their paths or times. The outputs last used are kept, up to LIMIT bytes.
//!
//! A kept output is an archive of its files: for each, a u32 name length, the name,
//! a u64 size and the bytes, all little-endian; the first file is the summary line
//! its run printed.

use crate::util::{RecompileError, Res, data_dir, os_error, read_file};
use sha2::{Digest, Sha256};
use std::path::{Path, PathBuf};

const LIMIT: u64 = 2 << 30;
const SUMMARY: &str = ".summary";

fn io(path: &Path) -> impl Fn(std::io::Error) -> RecompileError + '_ {
    move |e| os_error(&e, &path.to_string_lossy())
}

fn file_hash(path: &str) -> Res<String> {
    Ok(format!("{:x}", Sha256::digest(read_file(path)?)))
}

/// The key of an output: `files` are the arguments that name files (by argument,
/// None for one not given), `options` the others.
pub fn key(files: &[(&str, Option<&str>)], options: &[String]) -> Res<String> {
    let mut h = Sha256::new();
    h.update(b"recomp cache 2\n");
    let exe = std::env::current_exe().map_err(|e| RecompileError(e.to_string()))?;
    h.update(format!("recomp {}\n", file_hash(&exe.to_string_lossy())?));
    let mut data: Vec<PathBuf> = std::fs::read_dir(data_dir()).map_or(Vec::new(), |d| {
        d.flatten()
            .map(|e| e.path())
            .filter(|p| p.is_file())
            .collect()
    });
    data.sort();
    for path in data {
        let name = path.file_name().unwrap().to_string_lossy().into_owned();
        h.update(format!("{name} {}\n", file_hash(&path.to_string_lossy())?));
    }
    let mut files = files.to_vec();
    files.sort();
    for (arg, path) in files {
        let digest = match path {
            Some(p) => file_hash(p)?,
            None => "-".to_string(),
        };
        h.update(format!("{arg} {digest}\n"));
    }
    for o in options {
        h.update(format!("{o}\n"));
    }
    Ok(format!("{:x}", h.finalize()))
}

fn kept_path(cache: &str, k: &str) -> PathBuf {
    Path::new(cache).join(format!("{k}.kept"))
}

/// Writes the output kept as `k` to `out`; returns the summary line its run
/// printed, or None if it is not kept.
pub fn restore(cache: &str, k: &str, out: &str) -> Res<Option<String>> {
    let path = kept_path(cache, k);
    let data = match std::fs::read(&path) {
        Ok(d) => d,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return Ok(None),
        Err(e) => return Err(os_error(&e, &path.to_string_lossy())),
    };
    let out = Path::new(out);
    std::fs::create_dir_all(out).map_err(io(out))?;
    let mut at = 0usize;
    let mut line = String::new();
    while at < data.len() {
        let n = u32::from_le_bytes(data[at..at + 4].try_into().unwrap()) as usize;
        let name = std::str::from_utf8(&data[at + 4..at + 4 + n])
            .map_err(|e| RecompileError(e.to_string()))?;
        at += 4 + n;
        let size = u64::from_le_bytes(data[at..at + 8].try_into().unwrap()) as usize;
        at += 8;
        let bytes = &data[at..at + size];
        at += size;
        if name == SUMMARY {
            line = String::from_utf8_lossy(bytes).trim().to_string();
        } else {
            let target = out.join(name);
            std::fs::write(&target, bytes).map_err(io(&target))?;
        }
    }
    // The last used are kept: this one has been now.
    let f = std::fs::File::options()
        .write(true)
        .open(&path)
        .map_err(io(&path))?;
    f.set_modified(std::time::SystemTime::now())
        .map_err(io(&path))?;
    Ok(Some(line))
}

/// Keeps the output in `out`, whose run printed `line`, as `k`, and drops the
/// outputs used longest ago beyond LIMIT.
pub fn keep(cache: &str, k: &str, out: &str, line: &str) -> Res<()> {
    let dir = Path::new(cache);
    std::fs::create_dir_all(dir).map_err(io(dir))?;
    let mut data = Vec::new();
    let mut add = |name: &str, bytes: &[u8]| {
        data.extend_from_slice(&(name.len() as u32).to_le_bytes());
        data.extend_from_slice(name.as_bytes());
        data.extend_from_slice(&(bytes.len() as u64).to_le_bytes());
        data.extend_from_slice(bytes);
    };
    add(SUMMARY, format!("{line}\n").as_bytes());
    let out = Path::new(out);
    let mut names: Vec<String> = std::fs::read_dir(out)
        .map_err(io(out))?
        .flatten()
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .collect();
    names.sort();
    for name in names {
        let path = out.join(&name);
        add(&name, &std::fs::read(&path).map_err(io(&path))?);
    }
    let tmp = dir.join(format!("{k}.{}.tmp", std::process::id()));
    std::fs::write(&tmp, &data).map_err(io(&tmp))?;
    // Atomic: a build reading it never sees it half written.
    let target = kept_path(cache, k);
    if let Err(e) = std::fs::rename(&tmp, &target) {
        let _ = std::fs::remove_file(&tmp);
        return Err(os_error(&e, &target.to_string_lossy()));
    }
    let mut kept: Vec<(std::time::SystemTime, u64, PathBuf)> = std::fs::read_dir(dir)
        .map_err(io(dir))?
        .flatten()
        .filter(|e| e.file_name().to_string_lossy().ends_with(".kept"))
        .filter_map(|e| {
            let m = e.metadata().ok()?;
            Some((m.modified().ok()?, m.len(), e.path()))
        })
        .collect();
    kept.sort_by(|a, b| b.0.cmp(&a.0));
    let mut total = 0;
    for (_, size, path) in kept {
        total += size;
        if total > LIMIT && path != target {
            let _ = std::fs::remove_file(path);
        }
    }
    Ok(())
}
