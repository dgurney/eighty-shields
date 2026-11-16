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
    /// Paired checks keep each executable's audit/range/coverage evidence.
    pub fn child(&self, side: &str) -> LogDirs {
        let child = |p: &Option<PathBuf>| p.as_ref().map(|p| p.join(side));
        LogDirs {
            stack_audit: child(&self.stack_audit), heap_audit: child(&self.heap_audit),
            coverage: child(&self.coverage), shadow: child(&self.shadow), ranges: child(&self.ranges),
            value_dump: child(&self.value_dump), value_coverage: child(&self.value_coverage),
        }
    }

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
fn launch(exe: &Path, s: &Session, o: &Options, dir: &Path, prefix: Option<&Path>) -> Result<(std::process::ExitStatus, String, PathBuf), String> {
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
    if let Some(plan) = prefix { cmd.env("CIV3R_PREFIX_PLAN", plan); }
    else { cmd.env_remove("CIV3R_PREFIX_PLAN"); }
    if o.watch {
        // The scripts click where the game's screen is 1024x768, as on the offscreen
        // display, whatever the window.
        let settings = dir.join("civ3remaster.ini");
        io(&settings, std::fs::write(&settings, "[Display]\nGameWidth=1024\nGameHeight=768\n"))?;
        cmd.env("CIV3R_WATCH", "1").env("CIV3R_SETTINGS", settings);
    } else {
        cmd.env("SDL_VIDEO_DRIVER", "offscreen").env("SDL_AUDIO_DRIVER", "dummy").env("CIV3R_HEADLESS", "1");
        // SDL initializes D-Bus even with offscreen video. Headless playback has
        // no desktop services; prevent its persistent external connection from
        // entering a prefix snapshot (or the deterministic test's inputs).
        cmd.env("DBUS_SESSION_BUS_ADDRESS", "disabled:").env("DBUS_SYSTEM_BUS_ADDRESS", "disabled:");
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
    let status = crate::usage::status(&mut cmd, &format!("golden-session:{n}")).map_err(|e| format!("{}: {e}", exe.display()))?;
    let text = String::from_utf8_lossy(&io(&log_path, std::fs::read(&log_path))?).into_owned();
    Ok((status, text, overlay))
}

pub fn session(exe: &Path, s: &Session, o: &Options, dir: &Path) -> Result<Report, String> {
    let (status, text, overlay) = launch(exe, s, o, dir, None)?;
    if !status.success() {
        return Ok(Report { lines: Vec::new(), error: Some(format!("{}\n{}: the game failed", tail(&text), s.name)) });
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
        let hash = crate::usage::measure("save-normalize-hash", || save::hash(path, o.unset))?;
        r.lines.push(format!("{n}: save {hash} {}", path.file_name().unwrap().to_string_lossy()));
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

fn steps(s: &Session) -> Vec<&str> {
    s.script.split(';').map(str::trim).filter(|s| !s.is_empty()).collect()
}

fn same_fixture(a: &Job, b: &Job) -> bool {
    a.exe == b.exe && std::ptr::eq(a.options, b.options)
        && a.session.save == b.session.save && a.session.seed == b.session.seed
        && a.session.seeded == b.session.seeded && a.session.ini == b.session.ini
        && steps(a.session).first() == steps(b.session).first()
}

fn prefix_rejection(o: &Options) -> Option<String> {
    if !cfg!(target_os = "linux") { return Some("requires Linux".into()); }
    if o.watch { return Some("watch mode".into()); }
    let l = &o.logs;
    if [&l.stack_audit, &l.heap_audit, &l.coverage, &l.shadow, &l.ranges, &l.value_dump, &l.value_coverage].iter().any(|v| v.is_some()) {
        return Some("audit or coverage logs require fresh processes".into());
    }
    // New instrumentation needs explicit resource/counter ownership first.
    let unknown: Vec<_> = std::env::vars_os().filter_map(|(k, _)| {
        let k = k.to_string_lossy();
        (k.starts_with("CIV3R_") && !matches!(&*k, "CIV3R_JOBS" | "CIV3R_HEAVY" | "CIV3R_HEAVY_OWNER" | "CIV3R_HEAVY_PID" | "CIV3R_BOAT_RUN" | "CIV3R_BOAT_LOCK_FD" | "CIV3R_GOLDEN_WORK" | "CIV3R_PREFIX_REPLAY" | "CIV3R_PREFIX_CROSSCHECK" | "CIV3R_PROFILE" | "CIV3R_PROFILE_EVERY" | "CIV3R_SETTINGS")).then(|| k.into_owned())
    }).collect();
    (!unknown.is_empty()).then(|| format!("unsupported instrumentation: {}", unknown.join(", ")))
}

fn groups(jobs: &[Job]) -> Vec<Vec<usize>> {
    let enabled = !std::env::var("CIV3R_PREFIX_REPLAY").is_ok_and(|s| s == "0");
    let mut groups: Vec<Vec<usize>> = Vec::new();
    let mut declined = std::collections::BTreeSet::new();
    for (k, j) in jobs.iter().enumerate() {
        let safe = enabled && match prefix_rejection(j.options) {
            None => true,
            Some(reason) => {
                if declined.insert(j.options as *const Options as usize) {
                    eprintln!("prefix replay fallback: {reason}");
                }
                false
            }
        };
        if safe {
            if let Some(g) = groups.iter_mut().find(|g| same_fixture(&jobs[g[0]], j)) {
                g.push(k);
                continue;
            }
        }
        groups.push(vec![k]);
    }
    if enabled {
        eprintln!("prefix replay: {} candidate groups for {} sessions", groups.iter().filter(|g| g.len() > 1).count(), jobs.len());
    }
    groups
}

fn prefix_group(jobs: &[Job], group: &[usize]) -> Result<Option<Vec<Report>>, String> {
    if group.len() < 2 { return Ok(None); }
    if group.iter().any(|k| jobs[*k].session.script.trim_start().starts_with('@')) { return Ok(None); }
    let first = &jobs[group[0]];
    let all: Vec<Vec<&str>> = group.iter().map(|k| steps(jobs[*k].session)).collect();
    let mut cut = 0;
    for k in 0..all.iter().map(Vec::len).min().unwrap() {
        if !all.iter().all(|s| s[k] == all[0][k]) || all[0][k] == "quit" { break; }
        cut += 1;
    }
    cut = cut.min(all.iter().map(Vec::len).min().unwrap().saturating_sub(1));
    if cut == 0 || all.iter().flatten().any(|s| s.starts_with("shot ") || s.starts_with("pshot ") || s.starts_with("dialog ") || s.split_whitespace().next().is_some_and(|w| w.parse::<u64>().is_ok())) { return Ok(None); }
    let root = first.options.work.join(format!("prefix-{}{}", first.tag, first.session.name));
    std::fs::create_dir_all(&root).map_err(|e| e.to_string())?;
    let mut plan = format!("{cut}\n");
    let mut dirs = Vec::new();
    for (n, k) in group.iter().enumerate() {
        let j = &jobs[*k];
        let dir = j.options.work.join(format!("{}{}", j.tag, j.session.name));
        std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
        let suffix = dir.join("suffix.txt");
        std::fs::write(&suffix, all[n][cut..].join(";")).map_err(|e| e.to_string())?;
        let line = format!("{}\t{}\t{}\n", dir.join("overlay").display(), suffix.display(), dir.join("branch.log").display());
        if line.matches('\t').count() != 2 || line.matches('\n').count() != 1 { return Err("prefix paths contain a tab or newline".into()); }
        plan.push_str(&line);
        dirs.push(dir);
    }
    let plan_path = root.join("plan.tsv");
    std::fs::write(&plan_path, plan).map_err(|e| e.to_string())?;
    let (status, prefix, _) = launch(first.exe, first.session, first.options, &root, Some(&plan_path))?;
    if status.code() == Some(77) {
        eprintln!("{}: fresh replay fallback: {}", first.session.name, prefix.lines().last().unwrap_or("snapshot unavailable"));
        let _ = std::fs::remove_dir_all(root);
        return Ok(None);
    }
    let crosscheck = std::env::var("CIV3R_PREFIX_CROSSCHECK").is_ok_and(|s| s == "1");
    let mut out = Vec::new();
    for (k, dir) in group.iter().zip(&dirs) {
        let j = &jobs[*k];
        let log = std::fs::read_to_string(dir.join("branch.log")).unwrap_or_default();
        let code = std::fs::read_to_string(dir.join("branch.log.status")).unwrap_or_default();
        let mut r = if code.split_whitespace().next() == Some("0") {
            report(j.session, j.options, &dir.join("overlay"), &format!("{prefix}{log}"))?
        } else { Report { lines: Vec::new(), error: Some(format!("{}\n{}\nprefix branch {} failed", tail(&prefix), tail(&log), j.session.name)) } };
        if crosscheck {
            let fresh = dir.join("fresh");
            std::fs::create_dir(&fresh).map_err(|e| e.to_string())?;
            let cold = session(j.exe, j.session, j.options, &fresh)?;
            if r.lines != cold.lines || r.error != cold.error {
                r.error = Some(format!("prefix/fresh disagreement in {}\nprefix: {:?}\nfresh: {:?}", j.session.name, r, cold));
            }
        }
        out.push(r);
    }
    if !status.success() && out.iter().all(|r| r.error.is_none()) {
        out[0].error = Some(format!("prefix root failed: {status}\n{}", tail(&prefix)));
    }
    eprintln!("prefix replay: {}{} shared {cut} steps for {} sessions{}", first.tag, first.session.name, group.len(), if crosscheck { "; fresh crosscheck" } else { "" });
    let _ = std::fs::remove_dir_all(root);
    Ok(Some(out))
}

/// Plays the jobs, as many at once as `jobs`, refilling a slot as soon as a game ends;
/// the reports are in the jobs' order.
pub fn all(jobs: &[Job], max: usize) -> Vec<Report> {
    let groups = groups(jobs);
    let next = AtomicUsize::new(0);
    let results: Mutex<Vec<Option<Report>>> = Mutex::new(jobs.iter().map(|_| None).collect());
    std::thread::scope(|scope| {
        for _ in 0..max.clamp(1, jobs.len().max(1)) {
            scope.spawn(|| {
                loop {
                    let k = next.fetch_add(1, Ordering::Relaxed);
                    let Some(group) = groups.get(k) else { return };
                    let played = prefix_group(jobs, group);
                    for (n, id) in group.iter().enumerate() {
                        let j = &jobs[*id];
                        let dir = j.options.work.join(format!("{}{}", j.tag, j.session.name));
                        let r = match &played {
                            Ok(Some(reports)) => Ok(reports[n].clone()),
                            Ok(None) => std::fs::create_dir_all(&dir).map_err(|e| e.to_string()).and_then(|()| session(j.exe, j.session, j.options, &dir)),
                            Err(e) => Err(e.clone()),
                        };
                        let r = r.unwrap_or_else(|e| Report { lines: Vec::new(), error: Some(e) });
                        let _ = std::fs::remove_dir_all(&dir);
                        results.lock().unwrap()[*id] = Some(r);
                    }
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

    #[test]
    fn snapshot_identity_separates_executables_and_every_fixture_input() {
        let o = Options::default();
        let s = Session { script: "wait idle;hash;quit".into(), save: Some("save.SAV".into()), seed: Some("seed.SAV".into()), seeded: vec!["1000".into()], ini: vec!["AutosaveInterval=1".into()], ..Session::default() };
        let a = Job { exe: Path::new("on"), session: &s, options: &o, tag: String::new() };
        let b = Job { exe: Path::new("off"), session: &s, options: &o, tag: String::new() };
        assert!(!same_fixture(&a, &b));
        for field in 0..5 {
            let mut changed = s.clone();
            match field {
                0 => changed.save = Some("other.SAV".into()),
                1 => changed.seed = Some("other.SAV".into()),
                2 => changed.seeded.push("1001".into()),
                3 => changed.ini.push("AutoSave=0".into()),
                _ => changed.script = "wait 1;hash;quit".into(),
            }
            let b = Job { exe: a.exe, session: &changed, options: &o, tag: String::new() };
            assert!(!same_fixture(&a, &b));
        }
        let other = Options::default();
        assert!(!same_fixture(&a, &Job { exe: a.exe, session: &s, options: &other, tag: String::new() }));
    }

    #[test]
    fn paired_checks_keep_separate_evidence_paths() {
        let logs = LogDirs { ranges: Some("records".into()), coverage: Some("coverage".into()), ..LogDirs::default() };
        assert_eq!(logs.child("on").ranges, Some(PathBuf::from("records/on")));
        assert_eq!(logs.child("off").ranges, Some(PathBuf::from("records/off")));
        assert_eq!(logs.child("off").coverage, Some(PathBuf::from("coverage/off")));
        assert_eq!(logs.child("on").shadow, None);
    }
}
