//! Reuse of earlier passes: `golden gate` keeps each check that passed under a key
//! of everything that decides its result, and passes it again without running it
//! while that key is the same.
//!
//! An executable's key is what it loads: every section of its ELF file that is
//! loaded, but the stamps' (`.civ3_stamp`, which holds only the commit hash and
//! the inputs key and changes with almost every commit, platform/main) and the
//! build id (a hash of the whole file, stamps included), with the shared
//! libraries it resolves at run time. Cargo builds the same sources alike in
//! every checkout: the paths in the loaded sections are relative to the
//! checkout's root.
//!
//! Results live in plain `name = value` files beside the gate's receipts, one per
//! key, shared across checkouts and worktrees; the oldest go once there are too many.

use crate::save::sha256;
use sha2::{Digest, Sha256};
use std::collections::BTreeMap;
use std::os::unix::fs::MetadataExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

/// The stamps' section, which is no part of an executable's key, and the place
/// of the inputs key in it: after the commit's field, each of FIELD bytes
/// (platform/main's `Stamps`).
const STAMP: &str = ".civ3_stamp";
const FIELD: usize = 64;
/// The build id, a hash of the whole file, the stamps' section too.
const BUILD_ID: &str = ".note.gnu.build-id";
const KEEP: usize = 40_000;

/// A key over `name = value` lines, in their order.
pub fn key(fields: &[(&str, &str)]) -> String {
    let text: String = fields.iter().map(|(n, v)| format!("{n} = {v}\n")).collect();
    sha256(text.as_bytes())
}

/// The results directory, beside the receipts.
pub fn dir() -> PathBuf {
    crate::receipt::dir().with_file_name("civ3-results")
}

pub struct Store {
    dir: PathBuf,
}

impl Store {
    pub fn new(dir: PathBuf) -> Store {
        Store { dir }
    }

    fn path(&self, key: &str) -> PathBuf {
        self.dir.join(format!("{key}.pass"))
    }

    /// Whether a pass is kept for `key`. A hit is touched, so pruning keeps what is used.
    pub fn has(&self, key: &str) -> bool {
        let path = self.path(key);
        let found = std::fs::read_to_string(&path).is_ok_and(|t| t.lines().next() == Some(&format!("key = {key}")));
        if found {
            let _ = std::fs::File::options().append(true).open(&path).and_then(|f| f.set_modified(std::time::SystemTime::now()));
        }
        found
    }

    /// Keeps a pass, written whole under another name and renamed.
    pub fn put(&self, key: &str, fields: &[(String, String)]) -> std::io::Result<()> {
        std::fs::create_dir_all(&self.dir)?;
        let mut text = format!("key = {key}\n");
        for (n, v) in fields {
            text += &format!("{n} = {}\n", v.replace('\n', " "));
        }
        let partial = self.dir.join(format!(".{key}.{}", std::process::id()));
        std::fs::write(&partial, text)?;
        std::fs::rename(&partial, self.path(key))
    }

    /// Removes the least recently used passes beyond `keep`.
    pub fn prune(&self, keep: usize) {
        let Ok(entries) = std::fs::read_dir(&self.dir) else { return };
        let mut all: Vec<(std::time::SystemTime, PathBuf)> = entries.flatten()
            .filter(|e| e.file_name().to_string_lossy().ends_with(".pass"))
            .filter_map(|e| Some((e.metadata().ok()?.modified().ok()?, e.path())))
            .collect();
        if all.len() <= keep {
            return;
        }
        all.sort();
        for (_, p) in &all[..all.len() - keep] {
            let _ = std::fs::remove_file(p);
        }
    }

    pub fn prune_default(&self) {
        self.prune(KEEP);
    }
}

/// Content hashes of files, kept by device, inode, size and change time, so that a
/// file hashes once until it changes.
pub struct FileHashes {
    path: PathBuf,
    known: BTreeMap<String, String>,
    used: std::collections::BTreeSet<String>,
}

impl FileHashes {
    pub fn load(path: PathBuf) -> FileHashes {
        let known = std::fs::read_to_string(&path).unwrap_or_default().lines()
            .filter_map(|l| l.rsplit_once(' ').map(|(k, v)| (k.to_owned(), v.to_owned())))
            .collect();
        FileHashes { path, known, used: Default::default() }
    }

    fn stat_key(meta: &std::fs::Metadata) -> String {
        format!("{} {} {} {} {}", meta.dev(), meta.ino(), meta.size(), meta.mtime() * 1_000_000_000 + meta.mtime_nsec(), meta.ctime() * 1_000_000_000 + meta.ctime_nsec())
    }

    /// The hashes of `paths`, in their order, hashing the unknown ones on several threads.
    pub fn hash_all(&mut self, paths: &[PathBuf]) -> Result<Vec<String>, String> {
        let stats: Vec<String> = paths.iter()
            .map(|p| std::fs::metadata(p).map(|m| Self::stat_key(&m)).map_err(|e| format!("{}: {e}", p.display())))
            .collect::<Result<_, _>>()?;
        let todo: Vec<usize> = (0..paths.len()).filter(|k| !self.known.contains_key(&stats[*k])).collect();
        let next = std::sync::atomic::AtomicUsize::new(0);
        let found = std::sync::Mutex::new(Vec::new());
        let threads = std::thread::available_parallelism().map_or(4, |n| n.get()).min(8);
        std::thread::scope(|scope| {
            for _ in 0..threads {
                scope.spawn(|| loop {
                    let k = next.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
                    let Some(&i) = todo.get(k) else { return };
                    let r = std::fs::read(&paths[i]).map(|d| sha256(&d));
                    found.lock().unwrap().push((i, r.map_err(|e| format!("{}: {e}", paths[i].display()))));
                });
            }
        });
        for (i, r) in found.into_inner().unwrap() {
            self.known.insert(stats[i].clone(), r?);
        }
        self.used.extend(stats.iter().cloned());
        Ok(stats.iter().map(|s| self.known[s].clone()).collect())
    }

    /// Writes what it knows of the files it was asked about.
    pub fn save(&mut self) {
        let text: String = self.known.iter().filter(|(k, _)| self.used.contains(*k)).map(|(k, v)| format!("{k} {v}\n")).collect();
        let partial = self.path.with_extension(format!("{}.tmp", std::process::id()));
        if std::fs::write(&partial, text).is_ok() {
            let _ = std::fs::rename(&partial, &self.path);
        }
    }
}

/// A section of an ELF file.
struct Section<'a> {
    name: String,
    loaded: bool,
    address: u64,
    size: u64,
    /// Its bytes in the file: none for one that has none there, as `.bss`.
    content: &'a [u8],
}

/// An ELF file's sections; None for a file that isn't a 64-bit little-endian ELF
/// file, the hosts' (x86-64, ARM64).
fn sections(data: &[u8]) -> Option<Vec<Section<'_>>> {
    let bytes = |at: usize, n: usize| data.get(at..at.checked_add(n)?);
    let u16_at = |at| Some(u16::from_le_bytes(bytes(at, 2)?.try_into().ok()?) as usize);
    let u32_at = |at| Some(u32::from_le_bytes(bytes(at, 4)?.try_into().ok()?));
    let u64_at = |at| Some(u64::from_le_bytes(bytes(at, 8)?.try_into().ok()?));
    if bytes(0, 6)? != b"\x7fELF\x02\x01" {
        return None;
    }
    let (table, entry, count) = (u64_at(0x28)? as usize, u16_at(0x3a)?, u16_at(0x3c)?);
    // Each header's name (its offset in the names' section) and the section.
    let header = |k: usize| {
        let at = table.checked_add(k.checked_mul(entry)?)?;
        let (kind, flags, address, offset, size) = (u32_at(at + 4)?, u64_at(at + 8)?, u64_at(at + 16)?, u64_at(at + 24)?, u64_at(at + 32)?);
        // SHT_NOBITS has a size and no bytes in the file.
        let content = if kind == 8 { &[][..] } else { bytes(offset as usize, size as usize)? };
        // SHF_ALLOC: loaded.
        Some((u32_at(at)? as usize, Section { name: String::new(), loaded: flags & 2 != 0, address, size, content }))
    };
    let names = header(u16_at(0x3e)?)?.1.content;
    (0..count)
        .map(|k| {
            let (name, mut section) = header(k)?;
            let name = names.get(name..)?;
            section.name = String::from_utf8_lossy(&name[..name.iter().position(|&b| b == 0)?]).into_owned();
            Some(section)
        })
        .collect()
}

/// The hash of what an ELF file loads (each loaded section, by name, address and
/// size, and its bytes) but its stamps and build id; None for a file that isn't
/// ELF.
fn loaded(data: &[u8]) -> Option<String> {
    let mut h = Sha256::new();
    for s in sections(data)?.iter().filter(|s| s.loaded && s.name != STAMP && s.name != BUILD_ID) {
        h.update(format!("{} {:#x} {}\0", s.name, s.address, s.size).as_bytes());
        h.update(s.content);
    }
    Some(crate::save::hex(&h.finalize()))
}

/// The inputs key in an executable's stamps, as it was built (hex digits, or
/// "unknown" where it could not be taken).
fn stamped_key(data: &[u8]) -> Option<String> {
    let stamps = sections(data)?.into_iter().find(|s| s.name == STAMP)?;
    let field = stamps.content.get(FIELD..2 * FIELD)?;
    let end = field.iter().position(|&b| b == 0).unwrap_or(FIELD);
    Some(String::from_utf8_lossy(&field[..end]).into_owned())
}

/// The shared libraries that `exe` resolves at run time, by `ldd`.
fn runtime_libraries(exe: &Path) -> Result<Vec<PathBuf>, String> {
    let out = Command::new("ldd").arg(exe).stdin(Stdio::null()).output().map_err(|e| format!("ldd: {e}"))?;
    if !out.status.success() {
        return Err(format!("ldd {}: {}", exe.display(), String::from_utf8_lossy(&out.stderr).trim()));
    }
    let mut libs = Vec::new();
    for line in String::from_utf8_lossy(&out.stdout).lines() {
        let line = line.trim();
        let path = line.split_once("=> ").map_or(line, |(_, p)| p);
        if let Some(p) = path.split_whitespace().next().filter(|p| p.starts_with('/')) {
            libs.push(PathBuf::from(p));
        } else if line.contains("not found") {
            return Err(format!("ldd {}: {line}", exe.display()));
        }
    }
    Ok(libs)
}

/// What an executable loads and runs with, a line each, and its key, the hash of
/// those lines; Ok(None) where it can't be keyed (a host that isn't Linux, or a
/// file that isn't ELF), so that nothing of it is reused.
pub fn executable(exe: &Path, hashes: &mut FileHashes) -> Result<Option<(String, String)>, String> {
    if !cfg!(target_os = "linux") {
        return Ok(None);
    }
    let data = std::fs::read(exe).map_err(|e| format!("{}: {e}", exe.display()))?;
    let Some(sections) = loaded(&data) else { return Ok(None) };
    let mut manifest = format!("sections {sections}\n");
    let libs = runtime_libraries(exe)?;
    for (lib, hash) in libs.iter().zip(hashes.hash_all(&libs)?) {
        manifest += &format!("runtime {} {hash}\n", lib.display());
    }
    // A game directory beside the executable takes the place of the install's.
    manifest += &format!("bundled game {}\n", exe.with_file_name("game").exists());
    Ok(Some((sha256(manifest.as_bytes()), manifest)))
}

/// Whether the executable's inputs key, which network peers compare, is one that
/// can be compared: a hex key, not "unknown". The handshake depends on that and on
/// whether the peers' keys are equal, never on the key's value, and every game of
/// a session runs the same executable.
pub fn stamp_comparable(exe: &Path) -> bool {
    let key = std::fs::read(exe).ok().and_then(|data| stamped_key(&data));
    key.is_some_and(|k| !k.is_empty() && k.bytes().all(|b| b.is_ascii_hexdigit()))
}

/// The install as the game finds it: each file's place, size and modification time.
pub fn game(dir: &Path) -> Result<String, String> {
    fn walk(dir: &Path, root: &Path, out: &mut Vec<String>) -> Result<(), String> {
        let mut entries: Vec<_> = std::fs::read_dir(dir).map_err(|e| format!("{}: {e}", dir.display()))?.flatten().collect();
        entries.sort_by_key(|e| e.file_name());
        for e in entries {
            let p = e.path();
            let meta = std::fs::metadata(&p).map_err(|e| format!("{}: {e}", p.display()))?;
            if meta.is_dir() {
                walk(&p, root, out)?;
            } else {
                out.push(format!("{} {} {}", p.strip_prefix(root).unwrap().display(), meta.size(), meta.mtime() * 1_000_000_000 + meta.mtime_nsec()));
            }
        }
        Ok(())
    }
    let mut lines = Vec::new();
    walk(dir, dir, &mut lines)?;
    Ok(sha256(lines.join("\n").as_bytes()))
}

/// The golden tool's identity: its sources (`tools/tester`, and `tools/slot`, which
/// it links) and the Rust toolchain. `tools/tests/tool.sh` builds the tool from them
/// before it runs.
pub fn tester(repo: &Path) -> Result<String, String> {
    fn walk(dir: &Path, root: &Path, h: &mut Sha256) -> Result<(), String> {
        let mut entries: Vec<_> = std::fs::read_dir(dir).map_err(|e| format!("{}: {e}", dir.display()))?.flatten().collect();
        entries.sort_by_key(|e| e.file_name());
        for e in entries {
            let p = e.path();
            if e.file_name() == "target" {
                continue;
            }
            if p.is_dir() {
                walk(&p, root, h)?;
            } else {
                h.update(p.strip_prefix(root).unwrap().to_string_lossy().as_bytes());
                h.update([0]);
                h.update(std::fs::read(&p).map_err(|e| format!("{}: {e}", p.display()))?);
                h.update([0]);
            }
        }
        Ok(())
    }
    let mut h = Sha256::new();
    for sub in ["tools/tester", "tools/slot"] {
        walk(&repo.join(sub), repo, &mut h)?;
    }
    for tool in ["rustc", "cargo"] {
        let out = Command::new(tool).arg("-vV").stdin(Stdio::null()).output().map_err(|e| format!("{tool}: {e}"))?;
        h.update(&out.stdout);
    }
    Ok(crate::save::hex(&h.finalize()))
}

/// The variables of the environment that can change what a check finds, sorted;
/// not those of the lock, the slots and the run's bookkeeping.
pub fn environment() -> String {
    const BOOKKEEPING: &[&str] = &["CIV3R_HEAVY", "CIV3R_HEAVY_OWNER", "CIV3R_HEAVY_PID", "CIV3R_HEAVY_DIR", "CIV3R_SLOTS", "CIV3R_SLOT_DIR",
        "CIV3R_SLOT_MEM_FLOOR_MB", "CIV3R_JOBS", "CIV3R_MEM_FLOOR_MB", "CIV3R_MEM_PRESSURE", "CIV3R_DISK_FLOOR_MB", "CIV3R_BOAT_RUN",
        "CIV3R_BOAT_LOCK_FD", "CIV3R_GOLDEN_WORK", "CIV3R_SESSION_TIMEOUT", "CIV3R_PROFILE", "CIV3R_PROFILE_EVERY"];
    let decides = |k: &str| {
        (k.starts_with("CIV3R_") && !BOOKKEEPING.contains(&k))
            || k.starts_with("SDL_") || k.starts_with("LC_")
            || ["LD_LIBRARY_PATH", "LD_PRELOAD", "LANG", "TZ", "GOLDEN_UNSET", "COVERAGE_DIR", "VALUE_DUMP_DIR", "CIV3_DIR", "CIV3_REPO"].contains(&k)
    };
    let mut vars: Vec<(String, String)> = std::env::vars_os()
        .map(|(k, v)| (k.to_string_lossy().into_owned(), v.to_string_lossy().into_owned()))
        .filter(|(k, _)| decides(k))
        .collect();
    vars.sort();
    sha256(vars.iter().map(|(k, v)| format!("{k}={v}\n")).collect::<String>().as_bytes())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn scratch(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("civ3-reuse-{}-{name}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    /// A field of the stamps' section, NUL-padded.
    fn field(text: &str) -> Vec<u8> {
        let mut f = text.as_bytes().to_vec();
        f.resize(FIELD, 0);
        f
    }

    fn stamps(commit: &str, key: &str) -> Vec<u8> {
        [field(commit), field(key)].concat()
    }

    /// An ELF file of `sections` (name, loaded, bytes), its names' section last.
    fn elf(sections: &[(&str, bool, &[u8])]) -> Vec<u8> {
        let mut names = vec![0u8];
        let mut name_at = Vec::new();
        for (name, ..) in sections {
            name_at.push(names.len());
            names.extend(name.as_bytes());
            names.push(0);
        }
        name_at.push(names.len());
        names.extend(b".shstrtab\0");
        let mut data = vec![0u8; 64];
        data[..6].copy_from_slice(b"\x7fELF\x02\x01");
        let mut placed = Vec::new();
        for (.., content) in sections.iter().copied().chain([("", false, &names[..])]) {
            placed.push((data.len(), content.len()));
            data.extend(content);
        }
        let table = data.len();
        for (k, (offset, size)) in placed.iter().enumerate() {
            let loaded = sections.get(k).is_some_and(|s| s.1);
            let mut h = [0u8; 64];
            h[0..4].copy_from_slice(&(name_at[k] as u32).to_le_bytes());
            h[4..8].copy_from_slice(&1u32.to_le_bytes());
            h[8..16].copy_from_slice(&(if loaded { 2u64 } else { 0 }).to_le_bytes());
            h[16..24].copy_from_slice(&(0x1000 * k as u64).to_le_bytes());
            h[24..32].copy_from_slice(&(*offset as u64).to_le_bytes());
            h[32..40].copy_from_slice(&(*size as u64).to_le_bytes());
            data.extend(h);
        }
        data[0x28..0x30].copy_from_slice(&(table as u64).to_le_bytes());
        data[0x3a..0x3c].copy_from_slice(&64u16.to_le_bytes());
        data[0x3c..0x3e].copy_from_slice(&(placed.len() as u16).to_le_bytes());
        data[0x3e..0x40].copy_from_slice(&(sections.len() as u16).to_le_bytes());
        data
    }

    fn built(code: &[u8], stamped: &[u8], id: &[u8], debug: &[u8]) -> Vec<u8> {
        elf(&[(".text", true, code), (STAMP, true, stamped), (BUILD_ID, true, id), (".debug_info", false, debug)])
    }

    #[test]
    fn an_executable_is_keyed_by_what_it_loads_but_its_stamps() {
        let first = loaded(&built(b"code", &stamps("abc1234", "11"), b"id 1", b"debug 1")).unwrap();
        assert_eq!(loaded(&built(b"code", &stamps("def5678", "22"), b"id 2", b"debug 2")), Some(first.clone()),
            "only the stamps, the build id and what isn't loaded changed");
        assert_ne!(loaded(&built(b"cod3", &stamps("abc1234", "11"), b"id 1", b"debug 1")), Some(first));
        assert_eq!(loaded(b"#!/bin/sh\n"), None);
    }

    #[test]
    fn a_build_is_stamp_comparable_by_its_hex_inputs_key() {
        let d = scratch("stamps");
        let exe = d.join(crate::check::ON);
        assert!(!stamp_comparable(&exe), "no executable");
        std::fs::write(&exe, built(b"code", &stamps("unknown", "ba930ccf182e8636626181add4795681145fc3ef"), b"", b"")).unwrap();
        assert!(stamp_comparable(&exe));
        std::fs::write(&exe, built(b"code", &stamps("6d723d0a8", "unknown"), b"", b"")).unwrap();
        assert!(!stamp_comparable(&exe));
        std::fs::write(&exe, elf(&[(".text", true, b"code")])).unwrap();
        assert!(!stamp_comparable(&exe), "no stamps");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[cfg(target_os = "linux")]
    #[test]
    fn an_executable_is_keyed_with_its_libraries_and_a_bundled_game() {
        let d = scratch("executable");
        let exe = d.join(crate::check::ON);
        std::fs::copy("/proc/self/exe", &exe).unwrap();
        let mut h = FileHashes::load(d.join("hashes"));
        let (first, manifest) = executable(&exe, &mut h).unwrap().expect("keyed");
        assert!(manifest.starts_with("sections ") && manifest.contains("runtime /") && manifest.ends_with("bundled game false\n"), "{manifest}");
        std::fs::create_dir(d.join("game")).unwrap();
        assert_ne!(executable(&exe, &mut h).unwrap().expect("keyed").0, first);
        std::fs::write(&exe, "#!/bin/sh\n").unwrap();
        assert!(executable(&exe, &mut h).unwrap().is_none(), "a file that isn't ELF keys nothing");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn stores_passes_by_key_and_prunes_the_oldest() {
        let d = scratch("store");
        let s = Store::new(d.join("results"));
        let k = key(&[("kind", "session"), ("session", "sp/a")]);
        assert_ne!(k, key(&[("kind", "session"), ("session", "sp/b")]));
        assert!(!s.has(&k));
        s.put(&k, &[("kind".into(), "session".into())]).unwrap();
        assert!(s.has(&k));
        for n in 0..5 {
            s.put(&key(&[("n", &n.to_string())]), &[]).unwrap();
        }
        let old = std::time::SystemTime::now() - std::time::Duration::from_secs(3600);
        for e in std::fs::read_dir(d.join("results")).unwrap().flatten() {
            if !e.file_name().to_string_lossy().starts_with(&k) {
                std::fs::File::options().append(true).open(e.path()).unwrap().set_modified(old).unwrap();
            }
        }
        s.prune(2);
        assert_eq!(std::fs::read_dir(d.join("results")).unwrap().count(), 2);
        assert!(s.has(&k), "the most recently used stays");
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn every_field_of_a_result_is_in_its_key() {
        let fields = [("kind", "session"), ("session", "sp/a"), ("definition", "d"), ("expected", "e"), ("executable", "x"),
            ("tester", "t"), ("environment", "v"), ("game", "g"), ("stamp comparable", "true")];
        let base = key(&fields);
        for k in 0..fields.len() {
            let mut changed = fields;
            let other = format!("{}'", fields[k].1);
            changed[k].1 = &other;
            assert_ne!(key(&changed), base, "{}", fields[k].0);
        }
        // Not a field's value run into the next one's.
        assert_ne!(key(&[("a", "b c"), ("d", "e")]), key(&[("a", "b"), ("c d", "e")]));
    }

    #[test]
    fn the_install_is_keyed_by_each_file() {
        let d = scratch("install");
        std::fs::create_dir_all(d.join("Conquests")).unwrap();
        std::fs::write(d.join("Conquests/conquests.biq"), "biq").unwrap();
        let first = game(&d).unwrap();
        assert_eq!(game(&d).unwrap(), first);
        std::fs::write(d.join("Conquests/conquests.biq"), "biq 2").unwrap();
        assert_ne!(game(&d).unwrap(), first);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn a_file_hashes_again_once_it_changes() {
        let d = scratch("hashes");
        let f = d.join("x.o");
        std::fs::write(&f, "one").unwrap();
        let mut h = FileHashes::load(d.join("cache"));
        let first = h.hash_all(std::slice::from_ref(&f)).unwrap();
        h.save();
        let mut again = FileHashes::load(d.join("cache"));
        assert_eq!(again.hash_all(std::slice::from_ref(&f)).unwrap(), first);
        std::fs::write(&f, "two").unwrap();
        assert_ne!(again.hash_all(std::slice::from_ref(&f)).unwrap(), first);
        std::fs::remove_dir_all(&d).unwrap();
    }
}
