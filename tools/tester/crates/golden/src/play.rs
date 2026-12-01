//! Plays sessions: each in its own overlay, in parallel, under the machine's lock.
//!
//! Nothing in the install is modified: the save and all of the game's writes live in
//! the overlay. Its own conquests.ini keeps the install's preferences out of the run
//! but for the lines the session names (`ini`), and its "Latest Save" opens the Load dialog in a folder that holds only this save,
//! so the install's saves don't affect the hashes either. An empty Hall of Fame (a
//! line per score) hides the install's, and an empty campaigns' record (which the
//! game cannot map and so makes anew as it starts) hides the install's. The overlay
//! hides what the install holds in its Saves folder (CIV3R_OVERLAY_HIDE), whose
//! listing the Save dialog shows and the autosaves' rotation reads, so that only the
//! session's own saves are there.

use crate::save;
use crate::sessions::Session;
use std::os::unix::process::ExitStatusExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::Mutex;
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};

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
    /// Optional per-session diagnostic/coverage directories.
    pub logs: LogDirs,
    /// Each session in a process of its own, never from another's prefix.
    pub fresh: bool,
    pub jobs: usize,
}

/// Each named directory takes a file or folder per session (compiler coverage
/// profiles and value dumps).
#[derive(Clone, Default)]
pub struct LogDirs {
    pub coverage: Option<PathBuf>,
    pub value_dump: Option<PathBuf>,
    pub value_coverage: Option<PathBuf>,
}

impl LogDirs {
    /// Paired checks keep each executable's diagnostic/coverage evidence.
    pub fn child(&self, side: &str) -> LogDirs {
        let child = |p: &Option<PathBuf>| p.as_ref().map(|p| p.join(side));
        LogDirs {
            coverage: child(&self.coverage),
            value_dump: child(&self.value_dump),
            value_coverage: child(&self.value_coverage),
        }
    }

    pub fn from_env() -> LogDirs {
        let dir = |name: &str| std::env::var_os(name).filter(|v| !v.is_empty()).map(PathBuf::from);
        LogDirs {
            coverage: dir("COVERAGE_DIR"),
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

/// The runtime prints the guest fault before the backtrace and host log tail.
pub(crate) fn guest_fault(log: &str) -> Option<&str> {
    log.lines().rev()
        .filter_map(|line| line.split_once("] error").map(|(_, message)| message.trim_start()))
        .find(|message| message.starts_with("guest trap at ") ||
            message.starts_with("guest access violation at guest address "))
}

pub(crate) fn fault_signal(signal: i32) -> bool {
    matches!(signal, libc::SIGABRT | libc::SIGBUS | libc::SIGFPE | libc::SIGILL | libc::SIGSEGV)
}

fn with_guest_fault(log: &str, report: String) -> String {
    match guest_fault(log) {
        Some(fault) => format!("game fault: {fault}\n{report}"),
        None => report,
    }
}

fn fnv1a64(bytes: &[u8]) -> u64 {
    let mut hash: u64 = 0xcbf29ce484222325;
    for &byte in bytes {
        hash = (hash ^ u64::from(byte)).wrapping_mul(0x100000001b3);
    }
    hash
}

/// The lock file `platform/src/core/instance_lock.cpp` creates for `overlay`
/// on file-backed platforms (non-Linux Unix and older builds). Call while
/// `overlay` still exists so canonicalization matches `make_overlay`.
fn instance_lock_path(overlay: &Path) -> Option<PathBuf> {
    use std::os::unix::ffi::OsStrExt;
    let canonical = std::fs::canonicalize(overlay).ok()?;
    let dir = ["XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP", "TEMPDIR"]
        .into_iter()
        .find_map(|k| std::env::var_os(k).filter(|v| !v.is_empty()).map(PathBuf::from))
        .unwrap_or_else(std::env::temp_dir);
    let uid = unsafe { libc::getuid() };
    let hash = fnv1a64(canonical.as_os_str().as_bytes());
    Some(dir.join(format!("civ3remaster-{uid}-smciv3PTW21030-{hash:016x}.lock")))
}

/// Removes any single-instance lock file left behind by a killed or crashed
/// game that used `overlay`. Safe only after that process has been reaped.
pub(crate) fn remove_instance_lock(overlay: &Path) {
    if let Some(path) = instance_lock_path(overlay) {
        let _ = std::fs::remove_file(path);
    }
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

/// How long a session may play, CIV3R_SESSION_TIMEOUT seconds (0 for no limit). A
/// session that hangs would otherwise stall the whole run. The default is far past the
/// slowest builds' longest session.
fn session_limit() -> Option<std::time::Duration> {
    let seconds = std::env::var("CIV3R_SESSION_TIMEOUT").ok().and_then(|s| s.parse::<u64>().ok()).unwrap_or(1800);
    (seconds > 0).then(|| std::time::Duration::from_secs(seconds))
}

/// Plays a session with the executable, into `dir`, and says what it left. `sessions`
/// is how many the process plays: a prefix's root plays its group's.
fn launch(exe: &Path, s: &Session, o: &Options, dir: &Path, prefix: Option<&Path>, sessions: usize) -> Result<(std::process::ExitStatus, String, PathBuf), String> {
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
    if o.watch || s.game_display {
        // The scripts click where the game's screen is 1024x768, as on the offscreen
        // display, whatever the window.
        let settings = dir.join("civ3remaster.ini");
        let mut display = String::from("[Display]\nGameWidth=1024\nGameHeight=768\n");
        if s.game_display {
            // Refresh and Video Mode must reach the game's startup logic.
            display.push_str("ForceKeepRes=0\n");
        }
        io(&settings, std::fs::write(&settings, display))?;
        cmd.env("CIV3R_SETTINGS", settings);
    }
    if o.watch {
        cmd.env("CIV3R_WATCH", "1");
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
    if let Some(profraw) = file(&l.coverage, "profraw") {
        cmd.env("LLVM_PROFILE_FILE", profraw);
    }
    if let Some(gcov_dir) = folder(&l.coverage)? {
        cmd.env("GCOV_PREFIX", gcov_dir).env("GCOV_PREFIX_STRIP", "0");
    }
    for (var, value) in [
        ("CIV3R_VALUE_DUMP", folder(&l.value_dump)?),
        ("CIV3R_VALUE_COVERAGE", folder(&l.value_coverage)?),
        ("CIV3R_STATE_DUMP", folder(&l.value_coverage)?),
    ] {
        if let Some(v) = value {
            cmd.env(var, v);
        }
    }
    let limit = session_limit().map(|l| l * sessions as u32);
    let (status, late) = {
        let slots = crate::slots::Slots::acquire(1)?;
        slots.inherit(&mut cmd, prefix.is_some());
        crate::usage::status(&mut cmd, &format!("golden-session:{n}"), limit).map_err(|e| format!("{}: {e}", exe.display()))?
    };
    let text = String::from_utf8_lossy(&io(&log_path, std::fs::read(&log_path))?).into_owned();
    if late || !status.success() {
        remove_instance_lock(&overlay);
    }
    if late {
        return Err(format!("{}\n{n}: killed after {} s, the limit for {sessions} session(s) (CIV3R_SESSION_TIMEOUT)", tail(&text), limit.unwrap().as_secs()));
    }
    Ok((status, text, overlay))
}

pub fn session(exe: &Path, s: &Session, o: &Options, dir: &Path) -> Result<Report, String> {
    let (status, text, overlay) = launch(exe, s, o, dir, None, 1)?;
    if !status.success() {
        let report = format!("{}\n{}: the game failed", tail(&text), s.name);
        let report = if let Some(signal) = status.signal().filter(|&s| fault_signal(s)) {
            format!("game fault: native signal {signal}\n{report}")
        } else {
            with_guest_fault(&text, report)
        };
        return Ok(Report { lines: Vec::new(), error: Some(report) });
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
        r.error = Some(format!(
            "game output differs: {n}: expected {} value, {} screen and {memory_expected} state hashes, found {}, {} and {}\n{}",
            s.hashes, s.hashes, count("value"), count("screen"), count("state"), tail(log),
        ));
        return Ok(r);
    }
    let saves = autosaves(overlay);
    if saves.len() != s.autosaves {
        r.error = Some(format!("game output differs: {n}: expected {} autosaves, found {}", s.autosaves, saves.len()));
        return Ok(r);
    }
    // And those it made through the Save dialog, in the Saves folder, kept as
    // <session>-saved.SAV or <session>-saved-<k>.SAV.
    let saved = saves_in(&overlay.join("Conquests/Saves"));
    if saved.len() != s.saved {
        r.error = Some(format!("game output differs: {n}: expected {} saves in Saves, found {}", s.saved, saved.len()));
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
        r.error = Some(format!("game output differs: {n}: {removes} is still there"));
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
        && a.session.game_display == b.session.game_display
        && steps(a.session).first() == steps(b.session).first()
}

fn prefix_rejection(o: &Options) -> Option<String> {
    if !cfg!(target_os = "linux") { return Some("requires Linux".into()); }
    if o.watch { return Some("watch mode".into()); }
    if o.fresh { return Some("fresh processes requested".into()); }
    let l = &o.logs;
    if [&l.coverage, &l.value_dump, &l.value_coverage].iter().any(|v| v.is_some()) {
        return Some("coverage or value logs require fresh processes".into());
    }
    // New instrumentation needs explicit resource/counter ownership first.
    let unknown: Vec<_> = std::env::vars_os().filter_map(|(k, _)| {
        let k = k.to_string_lossy();
        (k.starts_with("CIV3R_") && !matches!(&*k, "CIV3R_JOBS" | "CIV3R_SLOTS" | "CIV3R_SLOT_DIR" | "CIV3R_SLOT_MEM_FLOOR_MB" | "CIV3R_CALL_SCRIBBLE" | "CIV3R_HEAVY" | "CIV3R_HEAVY_OWNER" | "CIV3R_HEAVY_PID" | "CIV3R_HEAVY_DIR" | "CIV3R_MEM_FLOOR_MB" | "CIV3R_MEM_PRESSURE" | "CIV3R_DISK_FLOOR_MB" | "CIV3R_BOAT_RUN" | "CIV3R_BOAT_LOCK_FD" | "CIV3R_GOLDEN_WORK" | "CIV3R_PREFIX_REPLAY" | "CIV3R_PREFIX_CROSSCHECK" | "CIV3R_PROFILE" | "CIV3R_PROFILE_EVERY" | "CIV3R_SETTINGS" | "CIV3R_SESSION_TIMEOUT")).then(|| k.into_owned())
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
                if declined.insert(reason.clone()) {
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

/// The steps that a group's sessions can play once, from one root: none for a single
/// session, a script read from a file, or one that takes screenshots, opens a dialog
/// or times its steps.
fn shared_steps(jobs: &[Job], group: &[usize]) -> usize {
    if group.len() < 2 { return 0; }
    if group.iter().any(|k| jobs[*k].session.script.trim_start().starts_with('@')) { return 0; }
    let all: Vec<Vec<&str>> = group.iter().map(|k| steps(jobs[*k].session)).collect();
    let mut cut = 0;
    for k in 0..all.iter().map(Vec::len).min().unwrap() {
        if !all.iter().all(|s| s[k] == all[0][k]) || all[0][k] == "quit" { break; }
        cut += 1;
    }
    cut = cut.min(all.iter().map(Vec::len).min().unwrap().saturating_sub(1));
    if all.iter().flatten().any(|s| s.starts_with("shot ") || s.starts_with("pshot ") || s.starts_with("dialog ") || s.split_whitespace().next().is_some_and(|w| w.parse::<u64>().is_ok())) { return 0; }
    cut
}

/// Sessions played together, in one worker: from one root's prefix of `cut` steps, or
/// each fresh where `cut` is 0.
#[derive(Debug, PartialEq)]
struct Unit {
    members: Vec<usize>,
    cut: usize,
}

/// How the jobs are played, decided from the job list and the worker budget alone, so
/// a run plays the same schedule every time and nothing estimates it from earlier ones.
///
/// A unit plays its sessions' shared prefix once, from a root (platform/src/core/prefix.cpp).
/// With the shared slot pool, the root then plays their suffixes side by side, each
/// in a slot of the pool as soon as it has one, so a unit takes about as long as its
/// longest session and a group stays whole. Units of more sessions start first, as
/// they hold the most work.
///
/// Without the pool (`serial`, the worker budget), the root plays the suffixes one
/// after another. That saves the prefix's CPU for all but one of them, and makes one
/// worker's chain longer than any of its sessions, which starts where its first
/// session would. So a unit holds at most half a worker's fair share of the sessions,
/// jobs / (2 * budget): on 24 workers, chains of 2 of the 109 sessions and of 4 of
/// `golden check`'s 218 plays, on 4 workers whole groups. Whole groups made 24 workers
/// slower than fresh playback (63 s against 47 s; the 11 spies sessions alone took
/// 58 s, the 3 doomstacked ones 48 s). A group is cut in its sessions' order, as
/// evenly as it divides, and units start in the order of their first session.
///
/// Either way, a part that cannot share a prefix (`shared_steps`) and a part of one
/// session play fresh, and each unit plays in a worker of its own.
fn units(jobs: &[Job], groups: Vec<Vec<usize>>, serial: Option<usize>) -> Vec<Unit> {
    let most = serial.map_or(usize::MAX, |budget| (jobs.len() / (2 * budget.max(1))).max(1));
    let mut out = Vec::new();
    for g in groups {
        let n = g.len().div_ceil(most);
        let mut rest = &g[..];
        for k in 0..n {
            let (part, after) = rest.split_at(g.len() / n + usize::from(k < g.len() % n));
            rest = after;
            match shared_steps(jobs, part) {
                0 => out.extend(part.iter().map(|k| Unit { members: vec![*k], cut: 0 })),
                cut => out.push(Unit { members: part.to_vec(), cut }),
            }
        }
    }
    if serial.is_none() {
        out.sort_by_key(|u| std::cmp::Reverse(u.members.len()));
    }
    out
}

fn prefix_group(jobs: &[Job], unit: &Unit) -> Result<Option<Vec<Report>>, String> {
    let (group, cut) = (&unit.members, unit.cut);
    let first = &jobs[group[0]];
    let all: Vec<Vec<&str>> = group.iter().map(|k| steps(jobs[*k].session)).collect();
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
    let (status, prefix, _) = launch(first.exe, first.session, first.options, &root, Some(&plan_path), group.len()).inspect_err(|_| {
        for d in dirs.iter().chain([&root]) {
            remove_instance_lock(&d.join("overlay"));
            let _ = std::fs::remove_dir_all(d);
        }
    })?;
    // The root writes a branch's status when the branch ends. With none, it never
    // branched: an executable built before prefix replay plays the whole script and
    // ignores the plan (a Civ3RemasterWithout that `ninja` left stale, as it is
    // EXCLUDE_FROM_ALL), and a root may end before the cut.
    let declined = if status.code() == Some(77) {
        Some(prefix.lines().last().unwrap_or("snapshot unavailable").to_owned())
    } else if !dirs.iter().any(|d| d.join("branch.log.status").exists()) {
        Some(format!("{} did not branch at step {cut} ({status})", first.exe.display()))
    } else { None };
    if let Some(why) = declined {
        eprintln!("{}{}: fresh replay fallback: {why}", first.tag, first.session.name);
        for d in dirs.iter().chain([&root]) { let _ = std::fs::remove_dir_all(d); }
        return Ok(None);
    }
    let crosscheck = std::env::var("CIV3R_PREFIX_CROSSCHECK").is_ok_and(|s| s == "1");
    let mut out = Vec::new();
    for (k, dir) in group.iter().zip(&dirs) {
        let j = &jobs[*k];
        let log = std::fs::read_to_string(dir.join("branch.log")).unwrap_or_default();
        let code = std::fs::read_to_string(dir.join("branch.log.status")).unwrap_or_default();
        let exit = code.split_whitespace().next().and_then(|s| s.parse::<i32>().ok());
        if exit != Some(0) {
            remove_instance_lock(&dir.join("overlay"));
        }
        let mut r = if exit == Some(0) {
            report(j.session, j.options, &dir.join("overlay"), &format!("{prefix}{log}"))?
        } else if exit.is_some_and(|code| fault_signal(code - 128)) {
            // A prefix status encodes signals as 128 + signo, which can also
            // be a normal exit code. A fresh process supplies the wait status.
            let fresh = dir.join("signal");
            std::fs::create_dir(&fresh).map_err(|e| e.to_string())?;
            session(j.exe, j.session, j.options, &fresh)?
        } else {
            let report = format!("{}\n{}\nprefix branch {} failed", tail(&prefix), tail(&log), j.session.name);
            Report { lines: Vec::new(), error: Some(with_guest_fault(&log, report)) }
        };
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
        let report = format!("prefix root failed: {status}\n{}", tail(&prefix));
        out[0].error = Some(with_guest_fault(&prefix, report));
    }
    eprintln!("prefix replay: {}{} shared {cut} steps for {} sessions{}", first.tag, first.session.name, group.len(), if crosscheck { "; fresh crosscheck" } else { "" });
    let _ = std::fs::remove_dir_all(root);
    Ok(Some(out))
}

/// Plays a unit's sessions, giving `done` each report with its job's place.
fn play_unit(jobs: &[Job], unit: &Unit, done: &dyn Fn(usize, Report)) {
    let played = if unit.cut > 0 { prefix_group(jobs, unit) } else { Ok(None) };
    for (n, id) in unit.members.iter().enumerate() {
        let j = &jobs[*id];
        let dir = j.options.work.join(format!("{}{}", j.tag, j.session.name));
        let r = match &played {
            Ok(Some(reports)) => Ok(reports[n].clone()),
            Ok(None) => std::fs::create_dir_all(&dir).map_err(|e| e.to_string()).and_then(|()| session(j.exe, j.session, j.options, &dir)),
            Err(e) => Err(e.clone()),
        };
        let _ = std::fs::remove_dir_all(&dir);
        done(*id, r.unwrap_or_else(|e| Report { lines: Vec::new(), error: Some(e) }));
    }
}

/// Plays the jobs, as many at once as `jobs`, refilling a slot as soon as a game ends
/// (`units`); the reports are in the jobs' order.
pub fn all(jobs: &[Job], max: usize) -> Vec<Report> {
    all_then(jobs, max, |_, _| {})
}

/// The same, with `done` called with each job's place and report as soon as it has
/// one: what it keeps of a job stays kept if a later one never ends.
pub fn all_then(jobs: &[Job], max: usize, done: impl Fn(usize, &Report) + Sync) -> Vec<Report> {
    all_until(jobs, max, |i, report| {
        done(i, report);
        false
    }).into_iter().map(|r| r.expect("every job was played")).collect()
}

/// Stops taking replay units once a report satisfies `stop`. Started units
/// finish, including any suffixes sharing the same prefix.
pub fn all_until(jobs: &[Job], max: usize, stop: impl Fn(usize, &Report) -> bool + Sync) -> Vec<Option<Report>> {
    let units = units(jobs, groups(jobs), (!crate::slots::pooled()).then_some(max));
    let results: Mutex<Vec<Option<Report>>> = Mutex::new(jobs.iter().map(|_| None).collect());
    let found = AtomicBool::new(false);
    let drained = AtomicBool::new(false);
    schedule(&units, max.clamp(1, jobs.len().max(1)), || {
        if crate::heavy::draining().is_some() {
            drained.store(true, Ordering::Relaxed);
            return true;
        }
        found.load(Ordering::Relaxed)
    }, |unit| {
        play_unit(jobs, unit, &|id, r| {
            if stop(id, &r) {
                found.store(true, Ordering::Relaxed);
            }
            results.lock().unwrap()[id] = Some(r);
        })
    });
    let results = results.into_inner().unwrap();
    if (drained.into_inner() && results.iter().any(Option::is_none)) || crate::heavy::drain_requested() {
        crate::heavy::exit_drained(&format!("playing {} of {} sessions", results.iter().flatten().count(), jobs.len()));
    }
    results
}

/// Plays the units on `threads` threads, each taking the next one as soon as it is
/// free. While `draining` says so, the units that play finish and no other starts;
/// whether that left some unplayed.
fn schedule<U: Sync>(units: &[U], threads: usize, draining: impl Fn() -> bool + Sync, play: impl Fn(&U) + Sync) -> bool {
    let next = AtomicUsize::new(0);
    std::thread::scope(|scope| {
        for _ in 0..threads {
            scope.spawn(|| {
                while !draining() {
                    let Some(unit) = units.get(next.fetch_add(1, Ordering::Relaxed)) else { return };
                    play(unit);
                }
            });
        }
    });
    // The threads stop taking units before the last only when draining.
    next.into_inner() < units.len()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::atomic::AtomicBool;

    #[test]
    fn reports_the_guest_fault_before_its_backtrace() {
        let log = concat!(
            "[    0.615] error guest trap at 005ea440 (thread 1): bad call\n",
            "[    0.615] error   host #20 Civ3Remaster\n",
        );
        assert_eq!(guest_fault(log), Some("guest trap at 005ea440 (thread 1): bad call"));
        assert_eq!(guest_fault("[    0.615] error host crash (signal 11) at 0x0\n"), None);
    }

    /// What `schedule` did with units that take the given milliseconds, the drain
    /// starting as the unit `drain_at` starts: the units started, those finished,
    /// and whether it drained.
    fn scheduled(millis: &[u64], threads: usize, drain_at: Option<usize>) -> (Vec<usize>, Vec<usize>, bool) {
        let units: Vec<usize> = (0..millis.len()).collect();
        let draining = AtomicBool::new(false);
        let (started, finished) = (Mutex::new(Vec::new()), Mutex::new(Vec::new()));
        let drained = schedule(&units, threads, || draining.load(Ordering::SeqCst), |&u| {
            started.lock().unwrap().push(u);
            if drain_at == Some(u) {
                draining.store(true, Ordering::SeqCst);
            }
            std::thread::sleep(std::time::Duration::from_millis(millis[u]));
            finished.lock().unwrap().push(u);
        });
        let sorted = |m: Mutex<Vec<usize>>| {
            let mut v = m.into_inner().unwrap();
            v.sort();
            v
        };
        (sorted(started), sorted(finished), drained)
    }

    #[test]
    fn a_drain_lets_the_playing_units_finish_and_starts_no_other() {
        // Unit 1 plays on while the other thread plays unit 0, then unit 2, which
        // starts the drain: 1 and 2 finish, and 3 to 5 never start.
        let (started, finished, drained) = scheduled(&[10, 300, 10, 10, 10, 10], 2, Some(2));
        assert_eq!(started, [0, 1, 2]);
        assert_eq!(finished, [0, 1, 2]);
        assert!(drained);
    }

    #[test]
    fn a_drain_after_the_last_unit_started_is_a_whole_run() {
        let (started, finished, drained) = scheduled(&[10, 10, 50], 2, Some(2));
        assert_eq!((started.len(), finished.len()), (3, 3));
        assert!(!drained);
        let (_, finished, drained) = scheduled(&[1; 7], 3, None);
        assert_eq!(finished, (0..7).collect::<Vec<_>>());
        assert!(!drained);
    }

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
        for field in 0..6 {
            let mut changed = s.clone();
            match field {
                0 => changed.save = Some("other.SAV".into()),
                1 => changed.seed = Some("other.SAV".into()),
                2 => changed.seeded.push("1001".into()),
                3 => changed.ini.push("AutoSave=0".into()),
                4 => changed.game_display = true,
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
        let logs = LogDirs { value_dump: Some("dumps".into()), coverage: Some("coverage".into()), ..LogDirs::default() };
        assert_eq!(logs.child("on").value_dump, Some(PathBuf::from("dumps/on")));
        assert_eq!(logs.child("off").value_dump, Some(PathBuf::from("dumps/off")));
        assert_eq!(logs.child("off").coverage, Some(PathBuf::from("coverage/off")));
        assert_eq!(logs.child("on").value_coverage, None);
    }

    fn session_of(name: &str, hashes: usize, script: &str) -> Session {
        Session { name: name.into(), hashes, script: script.into(), ..Session::default() }
    }

    #[test]
    fn units_keep_groups_whole_with_the_pool_and_cut_chains_without() {
        let o = Options::default();
        let mut s: Vec<Session> = "abcde".chars().map(|c| session_of(&c.to_string(), 1, &format!("wait idle;hash;key {c};quit"))).collect();
        s.push(session_of("f", 1, "wait idle;shot f.png;quit"));
        s.push(session_of("g", 1, "wait idle;hash;quit"));
        s.extend((0..5).map(|k| session_of(&format!("single{k}"), 1, "hash;quit")));
        let jobs: Vec<Job> = s.iter().map(|s| Job { exe: Path::new("on"), session: s, options: &o, tag: String::new() }).collect();
        let groups = || [vec![0, 1, 2, 3, 4], vec![5, 6]].into_iter().chain((7..12).map(|k| vec![k])).collect::<Vec<_>>();
        let shared = |m: &[usize]| Unit { members: m.to_vec(), cut: 2 };
        let fresh = |k: usize| Unit { members: vec![k], cut: 0 };
        // 12 jobs: at most 6, 3, 2 and 1 sessions a unit.
        for (budget, first) in [
            (0, vec![shared(&[0, 1, 2, 3, 4])]),
            (1, vec![shared(&[0, 1, 2, 3, 4])]),
            (2, vec![shared(&[0, 1, 2]), shared(&[3, 4])]),
            (3, vec![shared(&[0, 1]), shared(&[2, 3]), fresh(4)]),
            (4, (0..5).map(fresh).collect()),
            (24, (0..5).map(fresh).collect()),
        ] {
            let u = units(&jobs, groups(), Some(budget));
            assert_eq!(u, units(&jobs, groups(), Some(budget)));
            assert_eq!(u.iter().flat_map(|u| u.members.clone()).collect::<Vec<_>>(), (0..12).collect::<Vec<_>>());
            assert_eq!(u[..first.len()], first, "budget {budget}");
            // The group that takes a screenshot plays fresh, as do single sessions.
            assert_eq!(u[first.len()..], (5..12).map(fresh).collect::<Vec<_>>()[..]);
        }
        // With the pool, a group plays whole and before the sessions that play fresh.
        let mut together = vec![shared(&[0, 1, 2, 3, 4])];
        together.extend((5..12).map(fresh));
        assert_eq!(units(&jobs, groups(), None), together);
        let later = || [vec![7], vec![8], vec![0, 1, 2, 3, 4], vec![5, 6], vec![9], vec![10], vec![11]].into_iter().collect::<Vec<_>>();
        let mut first = vec![shared(&[0, 1, 2, 3, 4])];
        first.extend([7, 8, 5, 6, 9, 10, 11].map(fresh));
        assert_eq!(units(&jobs, later(), None), first);
    }

    /// A stand-in for the game: a `hash` step prints hashes named by its place in the
    /// whole script. With a plan, unless it `ignores` it as a game built before prefix
    /// replay does, it plays the prefix, then each branch into its log, as the game's
    /// root does.
    #[cfg(unix)]
    fn fake_game(dir: &Path, ignores: bool) -> PathBuf {
        use std::os::unix::fs::PermissionsExt;
        let script = format!(r#"#!/bin/sh
n=0
play() {{
	IFS=';'
	for s in $1; do
		IFS=' '
		if [ "$n" -lt "$2" ] && [ "$s" = hash ]; then echo "value hash $n"; echo "screen hash $n"; fi
		n=$((n+1))
	done
}}
if [ -z "$CIV3R_PREFIX_PLAN" ] || {ignores}; then play "$CIV3R_SCRIPT" 1000; exit 0; fi
read cut < "$CIV3R_PREFIX_PLAN"
play "$CIV3R_SCRIPT" "$cut"
tail -n +2 "$CIV3R_PREFIX_PLAN" | while IFS='	' read -r overlay suffix log; do
	cp -R "$CIV3R_OVERLAY" "$overlay"
	(n=$cut; play "$(cat "$suffix")" 1000) > "$log"
	echo "0 0 0 0" > "$log.status"
done
"#);
        let path = dir.join(if ignores { "ignores" } else { "forks" });
        std::fs::write(&path, script).unwrap();
        std::fs::set_permissions(&path, std::fs::Permissions::from_mode(0o755)).unwrap();
        // A process that another test's thread forked while the file was open for
        // writing holds it until its exec, and the system refuses to run the file
        // meanwhile: wait for that.
        while let Err(e) = std::process::Command::new(&path).env_remove("CIV3R_PREFIX_PLAN").env_remove("CIV3R_SCRIPT").status() {
            assert_eq!(e.kind(), std::io::ErrorKind::ExecutableFileBusy, "{}: {e}", path.display());
            std::thread::sleep(std::time::Duration::from_millis(1));
        }
        path
    }

    #[cfg(unix)]
    #[test]
    fn a_matching_report_stops_later_replays() {
        let dir = std::env::temp_dir().join(format!("civ3-golden-first-failure-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let exe = fake_game(&dir, false);
        let options = Options { work: dir.join("work"), fresh: true, ..Options::default() };
        let sessions = ["before", "mismatch", "after"].map(|name| session_of(name, 1, "hash;quit"));
        let jobs: Vec<Job> = sessions.iter().map(|s| Job { exe: &exe, session: s, options: &options, tag: String::new() }).collect();
        let reports = all_until(&jobs, 1, |i, r| i == 1 && r.error.is_none());
        assert!(reports[0].as_ref().is_some_and(|r| r.error.is_none()));
        assert!(reports[1].as_ref().is_some_and(|r| r.error.is_none()));
        assert!(reports[2].is_none());
        std::fs::remove_dir_all(dir).unwrap();
    }

    /// Plays a group from a shared prefix with the stand-in, and each session fresh.
    #[cfg(unix)]
    fn replay_and_fresh(ignores: bool) -> (Option<Vec<Report>>, Vec<Report>, Vec<Report>) {
        let dir = std::env::temp_dir().join(format!("civ3-golden-play-{}-{ignores}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let exe = fake_game(&dir, ignores);
        let o = Options { work: dir.join("work"), ..Options::default() };
        let s = [
            session_of("a", 2, "wait idle;hash;key a;hash;quit"),
            session_of("b", 3, "wait idle;hash;key b;hash;hash;quit"),
            session_of("c", 1, "wait idle;hash;key c;quit"),
        ];
        let jobs: Vec<Job> = s.iter().map(|s| Job { exe: &exe, session: s, options: &o, tag: "on-".into() }).collect();
        let unit = Unit { members: vec![0, 1, 2], cut: shared_steps(&jobs, &[0, 1, 2]) };
        assert_eq!(unit.cut, 2);
        let replayed = prefix_group(&jobs, &unit).unwrap();
        let played = Mutex::new(vec![Report::default(); 3]);
        play_unit(&jobs, &unit, &|id, r| played.lock().unwrap()[id] = r);
        let fresh = jobs.iter().map(|j| {
            let d = dir.join("fresh").join(&j.session.name);
            std::fs::create_dir_all(&d).unwrap();
            session(j.exe, j.session, j.options, &d).unwrap()
        }).collect();
        std::fs::remove_dir_all(&dir).unwrap();
        (replayed, played.into_inner().unwrap(), fresh)
    }

    #[cfg(unix)]
    #[test]
    fn a_replayed_group_reports_what_fresh_playback_does() {
        let (replayed, played, fresh) = replay_and_fresh(false);
        let replayed = replayed.expect("the root branched");
        assert!(fresh.iter().all(|r| r.error.is_none() && !r.lines.is_empty()), "{fresh:?}");
        assert_eq!(fresh[1].lines, ["b: value hash 1", "b: screen hash 1", "b: value hash 3", "b: screen hash 3", "b: value hash 4", "b: screen hash 4"]);
        for r in [&replayed, &played] {
            assert_eq!(r.iter().map(|r| (&r.lines, &r.error)).collect::<Vec<_>>(), fresh.iter().map(|r| (&r.lines, &r.error)).collect::<Vec<_>>());
        }
    }

    /// An executable built before prefix replay plays the root's whole script
    /// and never branches: its sessions play fresh, not as failed branches.
    #[cfg(unix)]
    #[test]
    fn a_root_that_never_branches_plays_its_sessions_fresh() {
        let (replayed, played, fresh) = replay_and_fresh(true);
        assert!(replayed.is_none());
        assert!(fresh.iter().all(|r| r.error.is_none() && !r.lines.is_empty()), "{fresh:?}");
        assert_eq!(played.iter().map(|r| (&r.lines, &r.error)).collect::<Vec<_>>(), fresh.iter().map(|r| (&r.lines, &r.error)).collect::<Vec<_>>());
    }

    #[cfg(unix)]
    #[test]
    fn removes_instance_lock_file_for_an_overlay() {
        assert_eq!(fnv1a64(b""), 0xcbf29ce484222325);
        assert_eq!(fnv1a64(b"foobar"), 0x85944171f73967e8);
        let dir = std::env::temp_dir().join(format!("civ3-golden-lock-{}", std::process::id()));
        let overlay = dir.join("overlay");
        let link = dir.join("link");
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&overlay).unwrap();
        std::os::unix::fs::symlink(&overlay, &link).unwrap();
        let path = instance_lock_path(&overlay).unwrap();
        assert_eq!(instance_lock_path(&link).as_ref(), Some(&path));
        let name = path.file_name().unwrap().to_string_lossy();
        let prefix = format!("civ3remaster-{}-smciv3PTW21030-", unsafe { libc::getuid() });
        assert!(name.starts_with(&prefix) && name.ends_with(".lock") && name.len() == prefix.len() + 16 + 5, "{name}");
        std::fs::write(&path, b"").unwrap();
        assert!(path.exists());
        remove_instance_lock(&link);
        assert!(!path.exists());
        remove_instance_lock(&link);
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
