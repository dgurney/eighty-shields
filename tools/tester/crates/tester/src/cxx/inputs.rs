//! Object-cache inputs. Directive processing observes transitive/system headers,
//! negative include lookups, macros and file-time macros, even after an edit
//! that preserves size and mtime. Opaque compiler wrappers compile fresh.

use sha2::{Digest, Sha256};
use std::collections::{BTreeSet, HashMap};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::Mutex;

pub struct Inputs {
    compiler: Option<[u8; 32]>,
    files: Mutex<HashMap<PathBuf, [u8; 32]>>,
}

fn program(name: &str) -> Option<PathBuf> {
    let path = Path::new(name);
    if path.components().count() > 1 { return path.canonicalize().ok(); }
    std::env::split_paths(&std::env::var_os("PATH")?).map(|p| p.join(name))
        .find(|p| p.is_file())?.canonicalize().ok()
}

fn toolchain(cxx: &str) -> Option<[u8; 32]> {
    if std::env::var_os("LD_PRELOAD").is_some() || std::env::var_os("LD_AUDIT").is_some() { return None; }
    let compiler = program(cxx)?;
    if !std::fs::read(&compiler).ok()?.starts_with(b"\x7fELF") { return None; }
    // -pipe removes GCC's random assembler temporary from the printed command.
    // The driver's expanded commands also name cc1plus/as and expose specs and
    // default configuration flags. No source or compilation is involved.
    let output = civ3_golden::usage::output(Command::new(cxx)
        .args(["-###", "-pipe", "-x", "c++", "-c", "/dev/null", "-o", "/dev/null"]), "compiler-identity").ok()?;
    if !output.status.success() { return None; }
    let mut text = output.stdout;
    text.extend(output.stderr);
    let mut tools = BTreeSet::from([compiler]);
    let printed = String::from_utf8_lossy(&text);
    let words = printed.split_whitespace().chain(printed.split('"').skip(1).step_by(2));
    for word in words {
        let word = word.trim_matches('"');
        let path = Path::new(word);
        if path.is_absolute() && word.contains('\\') { return None; }
        if path.is_absolute() && path.is_file() { tools.insert(path.canonicalize().ok()?); }
        else if matches!(word, "as" | "cc1plus") { tools.insert(program(word)?); }
    }
    let mut hash = Sha256::new();
    hash.update(&text);
    let environment: std::collections::BTreeMap<_, _> = std::env::vars_os()
        .filter(|(k, _)| !k.to_string_lossy().starts_with("CIV3R_") && !k.to_string_lossy().starts_with("DIFFTEST_"))
        .collect();
    hash.update(format!("{environment:?}"));
    // Only the known ELF drivers' command expansion has the meaning above.
    let text = String::from_utf8_lossy(&text);
    if !text.contains("clang version") && !text.contains("gcc version") { return None; }
    for tool in tools {
        hash.update(tool.as_os_str().as_encoded_bytes());
        hash.update(std::fs::read(&tool).ok()?);
        let linked = civ3_golden::usage::output(Command::new("ldd").arg(&tool).env("LC_ALL", "C"), "compiler-identity").ok()?;
        let libraries = String::from_utf8_lossy(&linked.stdout);
        if !linked.status.success() && !libraries.contains("statically linked") { return None; }
        for word in libraries.split_whitespace().filter(|w| w.starts_with('/')) {
            let path = Path::new(word).canonicalize().ok()?;
            hash.update(path.as_os_str().as_encoded_bytes());
            hash.update(std::fs::read(path).ok()?);
        }
    }
    Some(hash.finalize().into())
}

impl Inputs {
    pub fn new(cxx: &str) -> Self {
        Self { compiler: toolchain(cxx), files: Mutex::default() }
    }

    pub fn file(&self, path: &Path) -> Option<[u8; 32]> {
        let mut files = self.files.lock().unwrap();
        if let Some(hash) = files.get(path) { return Some(*hash); }
        let hash = Sha256::digest(std::fs::read(path).ok()?).into();
        files.insert(path.to_owned(), hash);
        Some(hash)
    }

    pub fn changed(&self, path: &Path) { self.files.lock().unwrap().remove(path); }

    fn header_times(hash: &mut Sha256, depfile: &Path) -> Option<()> {
        // Directive-only output leaves __TIMESTAMP__ unexpanded in ordinary
        // code. PCH validation also depends on the headers' size and mtime.
        let text = std::fs::read_to_string(depfile).ok()?.replace("\\\n", " ");
        if text.contains('\\') || text.matches(':').count() != 1 { return None; }
        let (_, paths) = text.split_once(':')?;
        for path in paths.split_whitespace() {
            let meta = std::fs::metadata(path).ok()?;
            let modified = meta.modified().ok()?.duration_since(std::time::UNIX_EPOCH).ok()?;
            hash.update(format!("{path:?} {} {} {}\n", meta.len(), modified.as_secs(), modified.subsec_nanos()));
        }
        Some(())
    }

    pub fn key(&self, cxx: &str, job: &super::Job, depfile: &Path) -> Result<Option<String>, String> {
        let Some(compiler) = self.compiler else { return Ok(None) };
        let output = civ3_golden::usage::output(Command::new(cxx).args(&job.flags)
            .env("SOURCE_DATE_EPOCH", "0").args(["-E", "-fdirectives-only", "-MD", "-MF"])
            .arg(depfile).arg(&job.src), "preprocess-cache-key")
            .map_err(|e| e.to_string())?;
        if !output.status.success() {
            return Err(format!("preprocessing {} failed:\n{}", job.src.display(), String::from_utf8_lossy(&output.stderr)));
        }
        let mut hash = Sha256::new();
        hash.update(compiler);
        hash.update(format!("{cxx:?} {:?}", job.flags));
        // Keep definitions and unexpanded code instead of expanding the large
        // typed-view macros. Conditional directives (including __has_include)
        // still run, so a new header or a changed branch changes this stream.
        hash.update(output.stdout);
        if Self::header_times(&mut hash, depfile).is_none() { return Ok(None); }
        if let Some(pch) = &job.pch {
            let Some(bytes) = self.file(pch) else { return Ok(None) };
            hash.update(bytes);
        }
        Ok(Some(format!("v4 {:x}", hash.finalize())))
    }
}
