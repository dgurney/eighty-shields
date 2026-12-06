//! Reuse of earlier passes: `golden gate` keeps each check that passed under a key
//! of everything that decides its result, and passes it again without running it
//! while that key is the same.
//!
//! An executable's key is what it was linked from, as the linker itself recorded
//! (`-Wl,--dependency-file`, which ninja keeps in its deps log; `ninja -t deps`):
//! the content of every object, archive and library it read, but the stamps'
//! object's (`civ3_stamp.o`, which holds only the commit hash and inputs key and
//! changes with almost every commit), with the link command, the C compiler that
//! drives the link and its linker, and the shared libraries it resolves at run
//! time. Archives
//! are keyed by their members' names and contents, not the dates `ar` gives them.
//!
//! Results live in plain `name = value` files beside the gate's receipts, one per
//! key, shared across checkouts and worktrees; the oldest go once there are too many.

use crate::save::sha256;
use sha2::{Digest, Sha256};
use std::collections::BTreeMap;
use std::os::unix::fs::MetadataExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

/// The stamps' object, the one link input that is no part of an executable's key.
const STAMP: &str = "civ3_stamp.o";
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

/// The SHA-256 of an `ar` archive's members, names and contents, without the
/// dates, owners and modes of their headers, which GNU ar sets from each object
/// file; None for a file that isn't one.
fn archive_hash(data: &[u8]) -> Option<String> {
    let body = data.strip_prefix(b"!<arch>\n")?;
    let mut h = Sha256::new();
    let mut at = 0;
    while at + 60 <= body.len() {
        let header = &body[at..at + 60];
        if &header[58..60] != b"`\n" {
            return None;
        }
        let size: usize = std::str::from_utf8(&header[48..58]).ok()?.trim().parse().ok()?;
        let start = at + 60;
        let end = start.checked_add(size).filter(|e| *e <= body.len())?;
        h.update(&header[..16]);
        h.update((size as u64).to_le_bytes());
        h.update(&body[start..end]);
        at = end + (size & 1);
    }
    (at == body.len()).then(|| crate::save::hex(&h.finalize()))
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
                    let r = std::fs::read(&paths[i]).map(|d| archive_hash(&d).unwrap_or_else(|| sha256(&d)));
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

fn ninja_tool(build: &Path, args: &[&str]) -> Result<String, String> {
    let out = Command::new("ninja").arg("-C").arg(build).args(args).stdin(Stdio::null()).output()
        .map_err(|e| format!("ninja {}: {e}", args.join(" ")))?;
    if !out.status.success() {
        return Err(format!("ninja -C {} {}: {}", build.display(), args.join(" "), String::from_utf8_lossy(&out.stderr).trim()));
    }
    Ok(String::from_utf8_lossy(&out.stdout).into_owned())
}

/// A path as the key names it: relative to the build or source tree where it is in
/// one, so that the same build in another checkout keys the same.
fn named(p: &str, build: &Path, repo: &Path) -> String {
    let b = build.display().to_string();
    let r = repo.display().to_string();
    if let Some(rest) = p.strip_prefix(&b) { format!("<build>{rest}") }
    else if let Some(rest) = p.strip_prefix(&r) { format!("<source>{rest}") }
    else { p.to_owned() }
}

fn which(program: &str) -> Option<PathBuf> {
    if program.contains('/') {
        return Some(PathBuf::from(program));
    }
    std::env::var_os("PATH").and_then(|path| std::env::split_paths(&path).map(|d| d.join(program)).find(|p| p.is_file()))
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

/// What an executable of the tree was made of and runs with, a line each, and its
/// key, the hash of those lines; Ok(None) where the build keeps no record of its
/// link inputs (a linker without dependency files, or a link newer than its record),
/// so that nothing of it can be reused.
pub fn executable(build: &Path, repo: &Path, target: &str, hashes: &mut FileHashes) -> Result<Option<(String, String)>, String> {
    if !cfg!(target_os = "linux") {
        return Ok(None);
    }
    // Absolute, so that the names of the trees replaced in the link command are
    // never part of a file's name (`build` in `_deps/sdl3-build/libSDL3.a`).
    let absolute = |p: &Path| std::path::absolute(p).map_err(|e| format!("{}: {e}", p.display()));
    let (build, repo) = (&absolute(build)?, &absolute(repo)?);
    let deps = ninja_tool(build, &["-t", "deps", target])?;
    let mut lines = deps.lines();
    if !lines.next().is_some_and(|l| l.ends_with("(VALID)")) {
        return Ok(None);
    }
    let inputs: Vec<&str> = lines.map(str::trim).filter(|l| !l.is_empty() && *l != STAMP && !l.ends_with(&format!("/{STAMP}"))).collect();
    if inputs.is_empty() {
        return Ok(None);
    }
    let mut manifest = String::new();
    let command = ninja_tool(build, &["-t", "commands", "-s", target])?;
    manifest += &format!("link {}\n", command.trim().replace(&build.display().to_string(), "<build>").replace(&repo.display().to_string(), "<source>"));
    let mut files: Vec<(String, PathBuf)> = inputs.iter().map(|p| (format!("input {}", named(p, build, repo)), build.join(p))).collect();
    // The C compiler links the executable.
    let driver = crate::check::cached(build, "CMAKE_C_COMPILER").ok_or_else(|| format!("{}: no CMAKE_C_COMPILER", build.display()))?;
    // A tree configured with a bare compiler name keeps it as given.
    let driver = which(&driver).ok_or_else(|| format!("{}: CMAKE_C_COMPILER {driver} is not in PATH", build.display()))?;
    files.push(("driver".into(), driver.clone()));
    for tool in ["ld", "collect2"] {
        let out = Command::new(&driver).arg(format!("-print-prog-name={tool}")).stdin(Stdio::null()).output().map_err(|e| format!("{}: {e}", driver.display()))?;
        let name = String::from_utf8_lossy(&out.stdout).trim().to_owned();
        if let Some(p) = which(&name).filter(|p| p.is_file()) {
            files.push((format!("tool {tool} {}", p.display()), p));
        }
    }
    let exe = build.join(target);
    for lib in runtime_libraries(&exe)? {
        files.push((format!("runtime {}", lib.display()), lib));
    }
    let paths: Vec<PathBuf> = files.iter().map(|(_, p)| p.clone()).collect();
    for ((what, _), hash) in files.iter().zip(hashes.hash_all(&paths)?) {
        manifest += &format!("{what} {hash}\n");
    }
    // A game directory beside the executable takes the place of the install's.
    manifest += &format!("bundled game {}\n", build.join("game").exists());
    let dir = build.join("civ3-link-inputs");
    std::fs::create_dir_all(&dir).map_err(|e| format!("{}: {e}", dir.display()))?;
    let path = dir.join(format!("{target}.txt"));
    std::fs::write(&path, &manifest).map_err(|e| format!("{}: {e}", path.display()))?;
    Ok(Some((sha256(manifest.as_bytes()), manifest)))
}

/// Whether the tree's inputs key, which network peers compare, is one that can be
/// compared: a hex key, not "unknown". The handshake depends on that and on whether
/// the peers' keys are equal, never on the key's value, and every game of a session
/// runs the same executable.
/// The key is the string that `civ3_inputs_key` returns in the stamps' source
/// (tools/stamp), which the build writes beside the stamps' object.
pub fn stamp_comparable(build: &Path) -> bool {
    let text = std::fs::read_to_string(build.join("generated/civ3_stamp.rs")).unwrap_or_default();
    let key = text.split_once("civ3_inputs_key").and_then(|(_, rest)| rest.split('"').nth(1));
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

/// What a tree's tests are, beyond its executables: its build files, which name
/// every test, command and flag.
pub fn tree(build: &Path) -> Result<String, String> {
    let mut h = Sha256::new();
    for f in ["build.ninja", "CMakeFiles/rules.ninja", "CTestTestfile.cmake", "CMakeCache.txt"] {
        let p = build.join(f);
        h.update(f.as_bytes());
        h.update(std::fs::read(&p).map_err(|e| format!("{}: {e}", p.display()))?);
    }
    Ok(crate::save::hex(&h.finalize()))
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

    fn member(name: &str, date: &str, data: &[u8]) -> Vec<u8> {
        let mut h = format!("{name:<16}{date:<12}{:<6}{:<6}{:<8}{:<10}`\n", "1000", "1000", "100644", data.len()).into_bytes();
        h.extend(data);
        if data.len() % 2 == 1 {
            h.push(b'\n');
        }
        h
    }

    #[test]
    fn archives_key_by_members_not_dates() {
        let ar = |date: &str, second: &[u8]| {
            let mut a = b"!<arch>\n".to_vec();
            a.extend(member("a.o/", date, b"abc"));
            a.extend(member("b.o/", date, second));
            a
        };
        let one = archive_hash(&ar("1700000000", b"xy")).unwrap();
        assert_eq!(one, archive_hash(&ar("1800000000", b"xy")).unwrap());
        assert_ne!(one, archive_hash(&ar("1700000000", b"xz")).unwrap());
        assert_eq!(archive_hash(b"not an archive"), None);
    }

    #[test]
    fn a_tree_is_stamp_comparable_by_its_hex_inputs_key() {
        let d = scratch("stamps");
        assert!(!stamp_comparable(&d), "no stamps");
        std::fs::create_dir_all(d.join("generated")).unwrap();
        // civ3-stamp's source, the commit's stamp before the key's.
        let stamps = |commit: &str, key: &str| {
            format!("#[unsafe(no_mangle)]\npub extern \"C\" fn civ3_build_commit() -> *const core::ffi::c_char {{\n\tc\"{commit}\".as_ptr()\n}}\n\n#[unsafe(no_mangle)]\npub extern \"C\" fn civ3_inputs_key() -> *const core::ffi::c_char {{\n\tc\"{key}\".as_ptr()\n}}\n")
        };
        let path = d.join("generated/civ3_stamp.rs");
        std::fs::write(&path, stamps("unknown", "ba930ccf182e8636626181add4795681145fc3ef")).unwrap();
        assert!(stamp_comparable(&d));
        std::fs::write(&path, stamps("6d723d0a8", "unknown")).unwrap();
        assert!(!stamp_comparable(&d));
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

    fn ninja(dir: &Path) {
        let out = Command::new("ninja").arg("-C").arg(dir).output().unwrap();
        assert!(out.status.success(), "{}", String::from_utf8_lossy(&out.stdout));
    }

    /// A tree whose `Civ3Remaster` "links" `a.o`, `lib.a` and the stamp library as
    /// a linker with a dependency file would, into a copy of a real executable.
    fn linked_tree(name: &str) -> PathBuf {
        let d = scratch(name);
        let exe = std::fs::read_link("/proc/self/exe").unwrap();
        std::fs::write(d.join("CMakeCache.txt"), "CMAKE_C_COMPILER:FILEPATH=/usr/bin/cc\n").unwrap();
        std::fs::write(d.join("build.ninja"), format!("rule link\n  command = cp {} $out && printf '%s: %s\\n' $out '$in' > $out.d\n  depfile = $out.d\n  deps = gcc\nbuild Civ3Remaster: link a.o lib.a {STAMP}\n", exe.display())).unwrap();
        std::fs::write(d.join("a.o"), "object").unwrap();
        let mut ar = b"!<arch>\n".to_vec();
        ar.extend(member("m.o/", "1700000000", b"member"));
        std::fs::write(d.join("lib.a"), &ar).unwrap();
        std::fs::write(d.join(STAMP), "stamp 1").unwrap();
        ninja(&d);
        d
    }

    fn exe_key(d: &Path) -> String {
        let mut h = FileHashes::load(d.join("hashes"));
        executable(d, Path::new("/nowhere"), "Civ3Remaster", &mut h).unwrap().expect("keyed").0
    }

    #[cfg(target_os = "linux")]
    #[test]
    fn an_executable_is_keyed_by_what_it_was_linked_from_but_the_stamps() {
        let d = linked_tree("linked");
        let first = exe_key(&d);
        let manifest = std::fs::read_to_string(d.join("civ3-link-inputs/Civ3Remaster.txt")).unwrap();
        assert!(manifest.contains("input a.o ") && manifest.contains("input lib.a ") && manifest.contains("runtime /"), "{manifest}");
        assert!(!manifest.contains(&format!("input {STAMP}")), "{manifest}");
        // Only the stamps changed, or an object was written again the same: a hit.
        std::fs::write(d.join(STAMP), "stamp 2").unwrap();
        std::fs::write(d.join("a.o"), "object").unwrap();
        let mut ar = b"!<arch>\n".to_vec();
        ar.extend(member("m.o/", "1800000000", b"member"));
        std::fs::write(d.join("lib.a"), &ar).unwrap();
        ninja(&d);
        assert_eq!(exe_key(&d), first);
        // An object, or an archive's member: a miss.
        std::fs::write(d.join("a.o"), "object 2").unwrap();
        ninja(&d);
        let second = exe_key(&d);
        assert_ne!(second, first);
        let mut ar = b"!<arch>\n".to_vec();
        ar.extend(member("m.o/", "1800000000", b"member 2"));
        std::fs::write(d.join("lib.a"), &ar).unwrap();
        ninja(&d);
        assert_ne!(exe_key(&d), second);
        // A link newer than its record keys nothing, so nothing is reused.
        std::thread::sleep(std::time::Duration::from_millis(20));
        std::fs::write(d.join("Civ3Remaster"), "relinked by hand").unwrap();
        let mut h = FileHashes::load(d.join("hashes"));
        assert!(executable(&d, Path::new("/nowhere"), "Civ3Remaster", &mut h).unwrap().is_none());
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
