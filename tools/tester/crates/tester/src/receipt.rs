//! The gate's receipts (AGENTS.md, "Checkpoints"; docs/testing.md, "Receipts"): a
//! passing run of the gate's checks leaves one for the inputs it ran on, which
//! tools/hooks/pre-push asks of a push to main. A receipt is a few `name = value`
//! lines in `<key>.<kind>` of the per-user receipts directory, keyed by the git tree
//! of the inputs (tools/hooks/inputs-tree.sh), so that every checkout and copy of
//! the same content shares it. Its kinds: `all`, `overrides` (an unweakened run of
//! the overrides suite) and `selfcheck` (the full self-check).

use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

/// The key of the inputs of the tree at `root` as they are on disk.
pub fn key(root: &Path) -> Result<String, String> {
    let script = root.join("tools/hooks/inputs-tree.sh");
    let out = Command::new("bash")
        .arg(&script)
        .arg("--worktree")
        .arg(root)
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("{}: {e}", script.display()))?;
    let key = String::from_utf8_lossy(&out.stdout).trim().to_owned();
    if !out.status.success() || key.is_empty() {
        return Err(format!("{}: {}", script.display(), String::from_utf8_lossy(&out.stderr).trim()));
    }
    Ok(key)
}

/// Where the receipts are: the user's, for every checkout, worktree and copy.
pub fn dir() -> PathBuf {
    let state = std::env::var_os("XDG_STATE_HOME")
        .filter(|s| !s.is_empty())
        .map_or_else(|| PathBuf::from(std::env::var_os("HOME").expect("HOME")).join(".local/state"), PathBuf::from);
    state.join("civ3-receipts")
}

pub struct Receipt {
    pub kind: &'static str,
    pub key: String,
    lines: Vec<(String, String)>,
}

impl Receipt {
    pub fn new(kind: &'static str, key: &str) -> Receipt {
        Receipt { kind, key: key.to_owned(), lines: Vec::new() }
    }

    pub fn add(&mut self, name: &str, value: impl Into<String>) {
        self.lines.push((name.to_owned(), value.into()));
    }

    /// What the run was: its time, its tree's commit, the tester, the compiler and
    /// the game install that the tester accepted.
    pub fn describe(&mut self, root: &Path, cxx: &str, game: &Path) {
        self.add("date", now());
        if root.join(".git").exists() {
            let head = Command::new("git").arg("-C").arg(root).args(["rev-parse", "HEAD"]).stderr(Stdio::null()).output();
            if let Some(head) = head.ok().filter(|h| h.status.success()) {
                self.add("head", String::from_utf8_lossy(&head.stdout).trim());
            }
        }
        self.add("tester", concat!("civ3-tester ", env!("CARGO_PKG_VERSION")));
        let version = Command::new(cxx).arg("--version").stderr(Stdio::null()).output();
        let version = version.map(|v| String::from_utf8_lossy(&v.stdout).lines().next().unwrap_or("").to_owned()).unwrap_or_default();
        self.add("compiler", format!("{cxx} ({version})"));
        for exe in civ3_recomp::testlift::GAME_FILES {
            let path = game.join("Conquests").join(exe);
            let md5 = civ3_recomp::pe::Image::load(&path.to_string_lossy()).map_or_else(|e| format!("unreadable: {}", e.0), |i| i.md5);
            self.add("game", format!("{} md5 {md5}", path.display()));
        }
    }

    pub fn text(&self) -> String {
        let mut text = format!("key = {}\nkind = {}\n", self.key, self.kind);
        for (name, value) in &self.lines {
            text += &format!("{name} = {value}\n");
        }
        text
    }

    /// Writes it into `dir` (whole or not at all), and a copy at `copy`; its path.
    pub fn write(&self, dir: &Path, copy: Option<&Path>) -> std::io::Result<PathBuf> {
        std::fs::create_dir_all(dir)?;
        let path = dir.join(format!("{}.{}", self.key, self.kind));
        let partial = dir.join(format!(".{}.{}.{}", self.key, self.kind, std::process::id()));
        std::fs::write(&partial, self.text())?;
        std::fs::rename(&partial, &path)?;
        if let Some(copy) = copy {
            std::fs::write(copy, self.text())?;
        }
        Ok(path)
    }
}

/// Why a run's inputs changed under it, or None where they didn't.
pub fn changed(start: &str, end: &str) -> Option<String> {
    (start != end).then(|| format!("the inputs changed during the run (key {start} at its start, {end} at its end)"))
}

/// A run of the overrides suite or of the self-check that may leave a receipt: its
/// inputs' key at its start.
pub struct Gate {
    kind: &'static str,
    root: PathBuf,
    start: String,
}

impl Gate {
    pub fn start(kind: &'static str, root: &Path) -> Result<Gate, String> {
        Ok(Gate { kind, root: root.to_owned(), start: key(root)? })
    }

    /// At the run's end with `status`: its receipt where it passed and its inputs are
    /// the same as at its start.
    pub fn finish(self, status: i32, game: &Path) {
        if status != 0 {
            return;
        }
        let end = match key(&self.root) {
            Ok(end) => end,
            Err(e) => return eprintln!("no {} receipt: {e}", self.kind),
        };
        if let Some(why) = changed(&self.start, &end) {
            return eprintln!("no {} receipt: {why}", self.kind);
        }
        let mut receipt = Receipt::new(self.kind, &end);
        receipt.describe(&self.root, &std::env::var("CXX").unwrap_or_else(|_| "g++".to_owned()), game);
        match receipt.write(&dir(), None) {
            Ok(path) => eprintln!("receipt: {}", path.display()),
            Err(e) => eprintln!("no {} receipt: {}: {e}", self.kind, dir().display()),
        }
    }
}

/// The time now, in UTC: 2026-11-18T12:34:56Z.
fn now() -> String {
    let t = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs()) as libc::time_t;
    let mut tm = unsafe { std::mem::zeroed::<libc::tm>() };
    unsafe { libc::gmtime_r(&t, &mut tm) };
    format!("{:04}-{:02}-{:02}T{:02}:{:02}:{:02}Z", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn writes_whole_receipts_by_key_and_kind() {
        let dir = std::env::temp_dir().join(format!("civ3-receipt-test-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let mut r = Receipt::new("overrides", "abc");
        r.add("phase unit", "1.0 s");
        let copy = dir.join("copy.txt");
        std::fs::create_dir_all(&dir).unwrap();
        let path = r.write(&dir.join("receipts"), Some(&copy)).unwrap();
        assert_eq!(path, dir.join("receipts/abc.overrides"));
        let text = std::fs::read_to_string(&path).unwrap();
        assert_eq!(text, "key = abc\nkind = overrides\nphase unit = 1.0 s\n");
        assert_eq!(std::fs::read_to_string(&copy).unwrap(), text);
        assert_eq!(std::fs::read_dir(dir.join("receipts")).unwrap().count(), 1);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn keys_this_checkout() {
        let root = Path::new(env!("CARGO_MANIFEST_DIR")).ancestors().nth(4).unwrap();
        let k = key(root).unwrap();
        assert!(k.len() == 40 && k.bytes().all(|b| b.is_ascii_hexdigit()), "{k}");
        assert!(key(&root.join("no such directory")).is_err());
    }

    #[test]
    fn dates_are_utc() {
        let d = now();
        assert_eq!(d.len(), 20);
        assert!(d.ends_with('Z') && d.as_bytes()[10] == b'T');
    }
}
