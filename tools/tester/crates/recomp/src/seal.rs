//! The seal of the generated data files that the repository holds (#398):
//! tools/tester/data/kept.toml (`recomp audit --kept`, through tools/tests/kept.sh),
//! ranges.bin (`recomp ranges merge`, through tools/tests/ranges.sh) and the `.meta`
//! files (`recomp trim-ghidra`). Their generators write, with the file, the
//! generator's name and version and the SHA-256 of the rest of the file; the inputs
//! that the check can tell without the generator's own (the game's binaries, the
//! sessions' definitions) are part of each file's format (kept.rs, ranges.rs).
//!
//! ```text
//! recomp sealed [<file>...]          checks the seals, of the repository's files by default
//! recomp sealed --convert            seals the files of before the seal, once
//! recomp merge3 <ancestor> <ours> <theirs> <path>
//!                                    git's merge driver (tools/hooks/merge-driver)
//! ```
//!
//! An edit that is not the generator's fails the check, as does a file of an older
//! version of its generator. Only a generation or a merge by the generator writes a
//! seal: there is no command that seals a file as it is, but the one-time conversion
//! of the files committed before the seal, which knows them by their digests.

use crate::kept;
use crate::metadata;
use crate::ranges;
use crate::util::{RecompileError, Res, path_str, repo_root};
use crate::value::{Reader, put_uleb};
use sha2::{Digest, Sha256};
use std::path::Path;

pub fn sha256_hex(data: &[u8]) -> String {
    Sha256::digest(data).iter().map(|b| format!("{b:02x}")).collect()
}

/// The generated files' kinds, each with its generator.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    Kept,
    Ranges,
    Meta,
}

impl Kind {
    /// The kind of a file by its name.
    pub fn of(path: &str) -> Option<Kind> {
        let name = Path::new(path).file_name()?.to_str()?;
        match name {
            "kept.toml" => Some(Kind::Kept),
            "ranges.bin" => Some(Kind::Ranges),
            _ if name.ends_with(".meta") => Some(Kind::Meta),
            _ => None,
        }
    }

    pub fn generator(self) -> &'static str {
        match self {
            Kind::Kept => kept::GENERATOR,
            Kind::Ranges => ranges::GENERATOR,
            Kind::Meta => metadata::GENERATOR,
        }
    }

    /// The generator's version: its author bumps it when the output's format or
    /// meaning changes.
    pub fn version(self) -> u64 {
        match self {
            Kind::Kept => kept::VERSION,
            Kind::Ranges => ranges::VERSION,
            Kind::Meta => metadata::VERSION,
        }
    }

    /// The command that writes the file again.
    pub fn remake(self) -> &'static str {
        match self {
            Kind::Kept => "run tools/tests/kept.sh, which writes it",
            Kind::Ranges => "record the sessions again with tools/tests/ranges.sh, which merges them onto it",
            Kind::Meta => "regenerate it with recomp trim-ghidra from re/'s export (docs/re/install.md, \"Regenerating the metadata\")",
        }
    }
}

/// A file's seal: its generator, the generator's version, and the SHA-256 of the file
/// without the seal.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Seal {
    pub generator: String,
    pub version: u64,
    pub sha256: String,
}

impl Seal {
    pub fn of(kind: Kind, content: &[u8]) -> Seal {
        Seal { generator: kind.generator().to_owned(), version: kind.version(), sha256: sha256_hex(content) }
    }

    /// The seal of the binary files: the generator's name, its version, the digest's
    /// 32 bytes.
    pub fn block(&self) -> Vec<u8> {
        let mut out = Vec::new();
        put_uleb(&mut out, self.generator.len() as u64);
        out.extend_from_slice(self.generator.as_bytes());
        put_uleb(&mut out, self.version);
        for k in (0..self.sha256.len()).step_by(2) {
            out.push(u8::from_str_radix(&self.sha256[k..k + 2], 16).expect("a digest is hex"));
        }
        out
    }

    /// Reads a block that `block` wrote, which is all of `data`.
    pub fn read_block(data: &[u8]) -> Res<Seal> {
        let mut r = Reader::new(data);
        let generator = r.text()?;
        let version = r.uleb()?;
        let digest = data.get(r.position()..).filter(|d| d.len() == 32).ok_or_else(|| RecompileError("its seal is no seal".into()))?;
        Ok(Seal { generator, version, sha256: digest.iter().map(|b| format!("{b:02x}")).collect() })
    }

    /// The seal of the TOML files, a line.
    pub fn line(&self) -> String {
        format!("seal = {{ generator = \"{}\", version = {}, sha256 = \"{}\" }}", self.generator, self.version, self.sha256)
    }

    pub fn read_line(line: &str) -> Res<Seal> {
        let bad = || RecompileError(format!("{line} is no seal"));
        let t: toml::Table = toml::from_str(line).map_err(|_| bad())?;
        let s = t.get("seal").and_then(toml::Value::as_table).ok_or_else(bad)?;
        let text = |k: &str| s.get(k).and_then(toml::Value::as_str).map(str::to_owned).ok_or_else(bad);
        let version = s.get("version").and_then(toml::Value::as_integer).and_then(|v| u64::try_from(v).ok()).ok_or_else(bad)?;
        Ok(Seal { generator: text("generator")?, version, sha256: text("sha256")? })
    }
}

/// A file as its kind holds its seal: the bytes the digest covers, and the seal, none
/// in a file of before it.
pub fn split(kind: Kind, data: &[u8]) -> Res<(Vec<u8>, Option<Seal>)> {
    match kind {
        Kind::Kept => {
            let text = std::str::from_utf8(data).map_err(|_| RecompileError("it is not UTF-8".into()))?;
            let (content, seal) = kept::split_seal(text);
            Ok((content.into_bytes(), seal.map(|l| Seal::read_line(&l)).transpose()?))
        }
        Kind::Ranges => {
            let (content, seal) = ranges::split_seal(data)?;
            Ok((content.to_vec(), seal.map(Seal::read_block).transpose()?))
        }
        Kind::Meta => {
            let (content, seal) = metadata::split_seal(data)?;
            Ok((content.to_vec(), seal.map(Seal::read_block).transpose()?))
        }
    }
}

/// The files of before the seal, as the repository had them when it came, by name and
/// SHA-256: the only unsealed files that the conversion seals and that a merge takes,
/// as the ancestor of a branch from before the seal.
const UNSEALED: &[(&str, &str)] = &[
    ("kept.toml", "70d44aa90c46468484a0d387aada6f880176893bbaf5a69edcaf46adbef80f55"),
    ("ranges.bin", "43d371db17a0ad832eda21fe1792975d336404e6ccb6e17cf4aa635761d21442"),
    ("Civ3Conquests.exe.meta", "56c253fedaaf72043209917e426a12b101d5eed7e1d784bf5f1683f151cc6096"),
    ("jgl.dll.meta", "46abd617d1e45a7e4ad8f476c24207cb16816a6e404a68e6e12fb733dff7a825"),
];

fn known_unsealed(data: &[u8]) -> bool {
    let digest = sha256_hex(data);
    UNSEALED.iter().any(|(_, d)| *d == digest)
}

/// What a file's seal says of it.
#[derive(Debug, PartialEq, Eq)]
pub enum State {
    /// Sealed by the generator's current version, and unchanged since.
    Sealed,
    /// Of before the seal, and one of the files the repository had then.
    Unsealed,
    /// Sealed by an older version of the generator, and unchanged since.
    Older(u64),
    /// Anything else, with why.
    Broken(String),
}

pub fn state(kind: Kind, data: &[u8]) -> State {
    let (content, seal) = match split(kind, data) {
        Ok(s) => s,
        Err(e) => return State::Broken(e.0),
    };
    let Some(seal) = seal else {
        return if known_unsealed(data) {
            State::Unsealed
        } else {
            State::Broken("it has no seal, so its generator did not write it (or one from before the seal did)".into())
        };
    };
    if seal.generator != kind.generator() {
        return State::Broken(format!("its seal names {}, not {}", seal.generator, kind.generator()));
    }
    if seal.sha256 != sha256_hex(&content) {
        return State::Broken("it was edited by hand: its seal is not of its content".into());
    }
    match seal.version.cmp(&kind.version()) {
        std::cmp::Ordering::Equal => State::Sealed,
        std::cmp::Ordering::Less => State::Older(seal.version),
        std::cmp::Ordering::Greater => State::Broken(format!("version {} of {} sealed it, which is newer than this one ({})", seal.version, kind.generator(), kind.version())),
    }
}

/// The verdict on files: errors fail the check, notes are what it found stale.
#[derive(Debug, Default)]
pub struct Verdict {
    pub errors: Vec<String>,
    pub notes: Vec<String>,
}

/// Checks a file: its seal, and the inputs its kind records against the repository's.
pub fn check_file(path: &str, root: &Path, out: &mut Verdict) {
    let Some(kind) = Kind::of(path) else {
        out.errors.push(format!("{path}: no generated file of recomp's"));
        return;
    };
    let data = match std::fs::read(path) {
        Ok(d) => d,
        Err(e) => {
            out.errors.push(format!("{path}: {e}"));
            return;
        }
    };
    let path = Path::new(path).strip_prefix(root).map_or_else(|_| path.to_owned(), path_str);
    let why = match state(kind, &data) {
        State::Sealed => None,
        State::Unsealed => Some("it is from before the seal (#398): recomp sealed --convert seals it".to_owned()),
        State::Older(v) => Some(format!("version {v} of {} wrote it, and this one is version {}: {}", kind.generator(), kind.version(), kind.remake())),
        State::Broken(why) => Some(format!(
            "{why}. Never edit it by hand: {}; git merges it with tools/hooks/merge-driver once tools/hooks/install.sh has run",
            kind.remake()
        )),
    };
    if let Some(why) = why {
        out.errors.push(format!("{path}: {why}"));
        return;
    }
    let found = match kind {
        Kind::Kept => kept::check_inputs(&data, root),
        Kind::Ranges => ranges::check_inputs(&data, root),
        Kind::Meta => Ok(Verdict::default()),
    };
    match found {
        Ok(v) => {
            out.errors.extend(v.errors.into_iter().map(|e| format!("{path}: {e}")));
            out.notes.extend(v.notes.into_iter().map(|n| format!("{path}: {n}")));
        }
        Err(e) => out.errors.push(format!("{path}: {}", e.0)),
    }
}

/// The generated files of the checkout at `root`.
pub fn repo_files(root: &Path) -> Vec<String> {
    let dir = root.join("tools/tester/data");
    ["kept.toml", "ranges.bin", "Civ3Conquests.exe.meta", "jgl.dll.meta"].iter().map(|f| path_str(&dir.join(f))).collect()
}

/// The check of a checkout's generated files, as ctest and the tester run it.
pub fn check_repo(root: &Path) -> Verdict {
    let mut v = Verdict::default();
    for f in repo_files(root) {
        check_file(&f, root, &mut v);
    }
    v
}

/// The one-time conversion: each of the repository's files that is one of before the
/// seal (UNSEALED), written again sealed by its generator's writer, its content as it
/// was. Any other file is left as it is.
fn convert() -> Res<()> {
    for path in repo_files(&repo_root()) {
        let kind = Kind::of(&path).expect("the repository's files are generated ones");
        let data = std::fs::read(&path).map_err(|e| RecompileError(format!("{path}: {e}")))?;
        if state(kind, &data) != State::Unsealed {
            eprintln!("{path}: not one of the files of before the seal; left as it is");
            continue;
        }
        let sealed = match kind {
            Kind::Kept => kept::convert(&data)?,
            Kind::Ranges => ranges::convert_unsealed(&data)?,
            Kind::Meta => metadata::convert_unsealed(&data)?,
        };
        std::fs::write(&path, sealed).map_err(|e| RecompileError(format!("{path}: {e}")))?;
        eprintln!("{path}: sealed");
    }
    Ok(())
}

/// `recomp sealed [--convert] [<file>...]`.
pub fn main(argv: &[String]) -> i32 {
    if argv == ["--convert"] {
        return match convert() {
            Ok(()) => 0,
            Err(e) => {
                eprintln!("error: {e}");
                1
            }
        };
    }
    if argv.iter().any(|a| a.starts_with('-')) {
        eprintln!("usage: recomp sealed [<file>...]\n       recomp sealed --convert");
        return 2;
    }
    let files = if argv.is_empty() { repo_files(&repo_root()) } else { argv.to_vec() };
    let mut v = Verdict::default();
    for f in &files {
        check_file(f, &repo_root(), &mut v);
    }
    for n in &v.notes {
        println!("note: {n}");
    }
    for e in &v.errors {
        eprintln!("error: {e}");
    }
    if v.errors.is_empty() {
        println!("{} generated files sealed by their generators", files.len());
        0
    } else {
        1
    }
}

/// Whether a merge takes the file: sealed by the generator's current version, or one
/// of before the seal.
fn mergeable(kind: Kind, which: &str, data: &[u8]) -> Res<()> {
    match state(kind, data) {
        State::Sealed | State::Unsealed => Ok(()),
        State::Older(v) => Err(RecompileError(format!("{which} is of version {v} of {}, this is version {}", kind.generator(), kind.version()))),
        State::Broken(why) => Err(RecompileError(format!("{which}: {why}"))),
    }
}

/// `recomp merge3 <ancestor> <ours> <theirs> <path>`: git's merge of a generated file
/// (`%O %A %B %P`), by its generator, written to `ours`; `ours` is left as it was where
/// the two sides cannot be merged.
pub fn merge3_main(argv: &[String]) -> i32 {
    let [ancestor, ours, theirs, path] = argv else {
        eprintln!("usage: recomp merge3 <ancestor> <ours> <theirs> <path>");
        return 2;
    };
    let Some(kind) = Kind::of(path) else {
        eprintln!("recomp merge3: {path} is no generated file of recomp's");
        return 2;
    };
    let run = || -> Res<Vec<u8>> {
        let read = |p: &String| std::fs::read(p).map_err(|e| RecompileError(format!("{p}: {e}")));
        let (a, o, t) = (read(ancestor)?, read(ours)?, read(theirs)?);
        mergeable(kind, "the ancestor", &a)?;
        mergeable(kind, "ours", &o)?;
        mergeable(kind, "theirs", &t)?;
        match kind {
            Kind::Kept => kept::merge3(&a, &o, &t),
            Kind::Ranges => ranges::merge3(&a, &o, &t),
            Kind::Meta => metadata::merge3(&a, &o, &t),
        }
    };
    match run() {
        Ok(merged) => match std::fs::write(ours, merged) {
            Ok(()) => {
                eprintln!("recomp merge3: {path} merged by {}", kind.generator());
                0
            }
            Err(e) => {
                eprintln!("recomp merge3: {ours}: {e}");
                1
            }
        },
        Err(e) => {
            eprintln!("recomp merge3: {path} cannot be merged mechanically: {e}. Take one side and {}", kind.remake());
            1
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn seals_round_trip() {
        let s = Seal::of(Kind::Ranges, b"abc");
        assert_eq!(Seal::read_block(&s.block()).unwrap(), s);
        let s = Seal::of(Kind::Kept, b"abc");
        assert_eq!(Seal::read_line(&s.line()).unwrap(), s);
        assert!(Seal::read_block(&s.block()[..10]).is_err());
    }
}
