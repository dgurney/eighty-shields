//! Plays sessions: each in its own overlay, in parallel, under the machine's lock.
//!
//! Nothing in the install is modified: the save and all of the game's writes live in
//! the overlay. Its own conquests.ini keeps the install's preferences out of the run
//! but for the lines the session names (`ini`), and its "Latest Save" opens the Load dialog in a folder that holds only this save,
//! so the install's saves don't affect the hashes either. An empty Hall of Fame (a
//! line per score) hides the install's, and an empty campaigns' record, which the
//! game cannot map and so makes anew as it starts (#165), the install's. The overlay
//! hides what the install holds in its Saves folder (CIV3R_OVERLAY_HIDE), whose
//! listing the Save dialog shows and the autosaves' rotation reads, so that only the
//! session's own saves are there.

use crate::save;
use crate::sessions::Session;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::Mutex;
use std::sync::atomic::{AtomicUsize, Ordering};

/// What a run asks of each session, beyond playing it.
#[derive(Clone, Default)]
pub struct Options {
    pub repo: PathBuf,
    pub game: PathBuf,
    /// Where the overlays live; emptied as sessions are done.
    pub work: PathBuf,
    /// The memory hashes, which the verdict doesn't use and cost time.
    pub memory: bool,
    /// Hash saves without the bytes the game never set.
    pub unset: bool,
    /// One at a time in a window, with sound, at the speed of a game played.
    pub watch: bool,
    /// Keep the saves here, as <session>.SAV or <session>-<k>.SAV.
    pub keep_saves: Option<PathBuf>,
    /// The audits' logs: an environment variable's value per session.
    pub logs: LogDirs,
    pub jobs: usize,
}

/// Each named directory takes a file or folder per session (the audits, coverage,
/// the shadow check and the value dumps of docs/ARCHITECTURE.md, "Testing aids").
#[derive(Clone, Default)]
pub struct LogDirs {
    pub stack_audit: Option<PathBuf>,
    pub heap_audit: Option<PathBuf>,
    pub coverage: Option<PathBuf>,
    pub shadow: Option<PathBuf>,
    pub ranges: Option<PathBuf>,
    pub value_dump: Option<PathBuf>,
    pub value_coverage: Option<PathBuf>,
}

impl LogDirs {
    pub fn from_env() -> LogDirs {
        let dir = |name: &str| std::env::var_os(name).filter(|v| !v.is_empty()).map(PathBuf::from);
        LogDirs {
            stack_audit: dir("STACK_AUDIT_DIR"),
            heap_audit: dir("HEAP_AUDIT_DIR"),
            coverage: dir("COVERAGE_DIR"),
            shadow: dir("SHADOW_DIR"),
            ranges: dir("RANGES_DIR"),
            value_dump: dir("VALUE_DUMP_DIR"),
            value_coverage: dir("VALUE_COVERAGE_DIR"),
        }
    }
}

/// A session's report: the lines the golden master compares, then what went wrong.
#[derive(Clone, Debug, Default)]
pub struct Report {
    pub lines: Vec<String>,
    pub error: Option<String>,
}

fn io<T>(path: &Path, r: std::io::Result<T>) -> Result<T, String> {
    r.map_err(|e| format!("{}: {e}", path.display()))
}

/// The session's overlay as the game finds it at startup.
fn set_up(s: &Session, o: &Options, overlay: &Path) -> Result<(), String> {
    let conquests = overlay.join("Conquests");
    io(&conquests, std::fs::create_dir_all(&conquests))?;
    for f in ["HighScores.cv3", "CampaignRecord.hof"] {
        let path = conquests.join(f);
        io(&path, std::fs::write(&path, b""))?;
    }
    let mut ini = if let Some(sav) = &s.save {
        let dir = conquests.join("Saves/Golden");
        io(&dir, std::fs::create_dir_all(&dir))?;
        let from = o.repo.join(sav);
        io(&from, std::fs::copy(&from, dir.join("golden.SAV")))?;
        b"[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Golden\\golden\r\n".to_vec()
    } else {
        b"[Conquests]\r\n".to_vec()
    };
    for line in &s.ini {
        ini.extend_from_slice(line.as_bytes());
        ini.extend_from_slice(b"\r\n");
    }
    let path = conquests.join("conquests.ini");
    io(&path, std::fs::write(&path, ini))?;
    // The autosaves the overlay starts with, of these years AD.
    if let Some(seed) = &s.seed {
        let dir = conquests.join("Saves/Auto");
        io(&dir, std::fs::create_dir_all(&dir))?;
        let from = o.repo.join(seed);
        for year in &s.seeded {
            io(&from, std::fs::copy(&from, dir.join(format!("Conquests Autosave {year} AD.SAV"))))?;
        }
    }
    Ok(())
}

/// The hashes in a log, as `(kind, hash)`, in its order.
fn hashes_in(log: &str) -> Vec<(&'static str, &str)> {
    let mut out = Vec::new();
    for line in log.lines() {
        for kind in ["state", "value", "screen"] {
            let mark = format!("{kind} hash ");
            let mut rest = line;
            while let Some(k) = rest.find(&mark) {
                let after = &rest[k + mark.len()..];
                let end = after.find(|c: char| !c.is_ascii_hexdigit() || c.is_ascii_uppercase()).unwrap_or(after.len());
                out.push((kind, &after[..end]));
                rest = &after[end..];
            }
        }
    }
    out
}

fn tail(log: &str) -> String {
    let lines: Vec<&str> = log.lines().collect();
    lines[lines.len().saturating_sub(20)..].join("\n")
}

/// The saved games that a session left in a folder of its overlay, by name.
fn saves_in(dir: &Path) -> Vec<PathBuf> {
    let mut found: Vec<PathBuf> = std::fs::read_dir(dir)
        .map(|d| d.flatten().map(|e| e.path()).filter(|p| p.extension().is_some_and(|x| x == "SAV")).collect())
        .unwrap_or_default();
    found.sort();
    found
}

/// Its autosaves.
pub fn autosaves(overlay: &Path) -> Vec<PathBuf> {
    saves_in(&overlay.join("Conquests/Saves/Auto"))
}

/// Plays a session with the executable, into `dir`, and says what it left.
pub fn session(exe: &Path, s: &Session, o: &Options, dir: &Path) -> Result<Report, String> {
    let overlay = dir.join("overlay");
    set_up(s, o, &overlay)?;
    let log_path = dir.join("log");
    let log = io(&log_path, std::fs::File::create(&log_path))?;
    let mut cmd = Command::new(exe);
    cmd.env("CIV3R_DETERMINISTIC", "1")
        .env("CIV3R_OVERLAY", &overlay)
        .env("CIV3R_OVERLAY_HIDE", "Conquests/Saves")
        .env("CIV3R_SCRIPT", &s.script)
        .env("CIV3_DIR", &o.game)
        .stdin(Stdio::null())
        .stdout(log.try_clone().map_err(|e| e.to_string())?)
        .stderr(log);
    if o.watch {
        // The scripts click where the game's screen is 1024x768, as on the offscreen
        // display, whatever the window.
        let settings = dir.join("civ3remaster.ini");
        io(&settings, std::fs::write(&settings, "[Display]\nGameWidth=1024\nGameHeight=768\n"))?;
        cmd.env("CIV3R_WATCH", "1").env("CIV3R_SETTINGS", settings);
    } else {
        cmd.env("SDL_VIDEO_DRIVER", "offscreen").env("SDL_AUDIO_DRIVER", "dummy").env("CIV3R_HEADLESS", "1");
    }
    if !o.memory {
        cmd.env("CIV3R_NO_MEMORY_HASH", "1");
    }
    let n = &s.name;
    let l = &o.logs;
    let file = |dir: &Option<PathBuf>, ext: &str| dir.as_ref().map(|d| d.join(format!("{n}.{ext}")));
    let folder = |dir: &Option<PathBuf>| -> Result<Option<PathBuf>, String> {
        let Some(d) = dir.as_ref().map(|d| d.join(n)) else { return Ok(None) };
        io(&d, std::fs::create_dir_all(&d))?;
        Ok(Some(d))
    };
    for (var, value) in [
        ("CIV3R_STACK_AUDIT", file(&l.stack_audit, "tsv")),
        ("CIV3R_HEAP_AUDIT", file(&l.heap_audit, "tsv")),
        ("CIV3R_COVERAGE", file(&l.coverage, "tsv")),
        ("CIV3R_SHADOW_LOG", file(&l.shadow, "txt")),
        ("CIV3R_RANGES", file(&l.ranges, "ranges")),
        ("CIV3R_VALUE_DUMP", folder(&l.value_dump)?),
        ("CIV3R_VALUE_COVERAGE", folder(&l.value_coverage)?),
        ("CIV3R_STATE_DUMP", folder(&l.value_coverage)?),
    ] {
        if let Some(v) = value {
            cmd.env(var, v);
        }
    }
    let status = cmd.status().map_err(|e| format!("{}: {e}", exe.display()))?;
    let text = String::from_utf8_lossy(&io(&log_path, std::fs::read(&log_path))?).into_owned();
    if !status.success() {
        return Ok(Report { lines: Vec::new(), error: Some(format!("{}\n{n}: the game failed", tail(&text))) });
    }
    report(s, o, &overlay, &text)
}

/// Its value and screen hashes (and memory ones if asked for), of which there must be
/// as many as it expects, then those of its autosaves and of the saves it made through
/// the Save dialog, of which there must be as many as it expects, and of the Hall of Fame and the campaigns' record that it left, but
/// an empty one. A session that went otherwise has what it has and an error, as does
/// one that left the autosave it should have removed.
fn report(s: &Session, o: &Options, overlay: &Path, log: &str) -> Result<Report, String> {
    let n = &s.name;
    let found = hashes_in(log);
    let mut r = Report::default();
    for (kind, hash) in &found {
        r.lines.push(format!("{n}: {kind} hash {hash}"));
    }
    let count = |kind: &str| found.iter().filter(|(k, _)| *k == kind).count();
    let memory_expected = if o.memory { s.hashes } else { 0 };
    if count("state") != memory_expected || count("value") != s.hashes || count("screen") != s.hashes {
        r.error = Some(format!("{}\n{n}: expected {} value and screen hashes", tail(log), s.hashes));
        return Ok(r);
    }
    let saves = autosaves(overlay);
    if saves.len() != s.autosaves {
        r.error = Some(format!("{n}: expected {} autosaves, found {}", s.autosaves, saves.len()));
        return Ok(r);
    }
    // And those it made through the Save dialog, in the Saves folder, kept as
    // <session>-saved.SAV or <session>-saved-<k>.SAV.
    let saved = saves_in(&overlay.join("Conquests/Saves"));
    if saved.len() != s.saved {
        r.error = Some(format!("{n}: expected {} saves in Saves, found {}", s.saved, saved.len()));
        return Ok(r);
    }
    for (k, path) in saves.iter().chain(&saved).enumerate() {
        r.lines.push(format!("{n}: save {} {}", save::hash(path, o.unset)?, path.file_name().unwrap().to_string_lossy()));
        if let Some(keep) = &o.keep_saves {
            io(keep, std::fs::create_dir_all(keep))?;
            let name = if k >= saves.len() {
                let k = k - saves.len();
                if s.saved == 1 { format!("{n}-saved.SAV") } else { format!("{n}-saved-{k}.SAV") }
            } else if s.autosaves == 1 {
                format!("{n}.SAV")
            } else {
                format!("{n}-{k}.SAV")
            };
            io(path, std::fs::copy(path, keep.join(name)))?;
        }
    }
    for f in ["HighScores.cv3", "CampaignRecord.hof"] {
        let path = overlay.join("Conquests").join(f);
        let data = io(&path, std::fs::read(&path))?;
        if !data.is_empty() {
            r.lines.push(format!("{n}: file {} {f}", save::sha256(&data)));
        }
    }
    if let Some(removes) = &s.removes
        && overlay.join("Conquests/Saves/Auto").join(removes).exists()
    {
        r.error = Some(format!("{n}: {removes} is still there"));
    }
    Ok(r)
}

/// A session to play, with the executable that plays it.
pub struct Job<'a> {
    pub exe: &'a Path,
    pub session: &'a Session,
    pub options: &'a Options,
    /// Tells apart two plays of one session.
    pub tag: String,
}

/// Plays the jobs, as many at once as `jobs`, refilling a slot as soon as a game ends;
/// the reports are in the jobs' order.
pub fn all(jobs: &[Job], max: usize) -> Vec<Report> {
    let next = AtomicUsize::new(0);
    let results: Mutex<Vec<Option<Report>>> = Mutex::new(jobs.iter().map(|_| None).collect());
    std::thread::scope(|scope| {
        for _ in 0..max.clamp(1, jobs.len().max(1)) {
            scope.spawn(|| {
                loop {
                    let k = next.fetch_add(1, Ordering::Relaxed);
                    let Some(j) = jobs.get(k) else { return };
                    let dir = j.options.work.join(format!("{}{}", j.tag, j.session.name));
                    let r = std::fs::create_dir_all(&dir).map_err(|e| e.to_string()).and_then(|()| session(j.exe, j.session, j.options, &dir));
                    let r = r.unwrap_or_else(|e| Report { lines: Vec::new(), error: Some(e) });
                    // The overlay's bytes are hashed; the disk is the next session's.
                    let _ = std::fs::remove_dir_all(&dir);
                    results.lock().unwrap()[k] = Some(r);
                }
            });
        }
    });
    results.into_inner().unwrap().into_iter().map(|r| r.expect("every job was played")).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn finds_hashes_as_the_log_has_them() {
        let log = "[ 1.0] info  autotest: state hash 00ff\n[ 1.0] info  autotest: value hash abc (3 pointers hashed as not null)\nnothing\n[ 1.1] info  autotest: screen hash 12\n";
        assert_eq!(hashes_in(log), [("state", "00ff"), ("value", "abc"), ("screen", "12")]);
    }
}
