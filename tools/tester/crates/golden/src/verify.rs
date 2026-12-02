//! Committed expected session hashes (`tools/tests/golden-hashes.txt`):
//! records the machine-independent hashes (`value hash`, `--unset` `save`, and
//! `file` lines) of every single-player and multiplayer session and checks any
//! single build against them without needing a second build.
//!
//! Screen hashes and memory hashes are excluded: value, `--unset` save, and
//! file hashes match across x86-64 GCC, x86-64 Clang, arm64 Linux, and macOS
//! Apple Silicon, whereas memory hashes are build-specific and screen hashes
//! depend on the renderer and host `libm`.

use crate::check;
use crate::key;
#[cfg(unix)]
use crate::mp;
use crate::play::{self, Job, Options};
use crate::sessions;
use std::collections::BTreeMap;
use std::path::Path;

/// Where the expected session hashes live in the repository. Stored under
/// `tools/tests/` (beside `golden-sessions.txt` and `mp-sessions.txt`).
pub const FILE: &str = "tools/tests/golden-hashes.txt";

const HEADER: &str = "\
# Expected machine-independent session hashes for `golden verify`.
# Written by `golden record`.
# Do not edit by hand; re-run `golden record [build]` when a session or save changes.
#
# Format (plain text):
#   sp <session> key <sha256>
#   mp <session> key <sha256>
#   <hash line>   (value hash, --unset save, or file line, in step order)
";

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Entry {
    pub key: String,
    pub lines: Vec<String>,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Recorded {
    pub sp: BTreeMap<String, Entry>,
    pub mp: BTreeMap<String, Entry>,
}

/// Keeps only the machine-independent lines of a session report: `value hash`,
/// `--unset` `save`, and `file` lines, dropping `screen hash` and `state hash`.
pub fn portable_lines(lines: &[String]) -> Vec<String> {
    lines
        .iter()
        .filter(|l| !l.contains(": screen hash ") && !l.contains(": state hash "))
        .cloned()
        .collect()
}

pub fn parse(text: &str) -> Result<Recorded, String> {
    let mut rec = Recorded::default();
    let mut current: Option<(bool, String)> = None; // (is_mp, name)
    for (idx, raw) in text.lines().enumerate() {
        let line = raw.trim_end();
        if line.is_empty() || line.starts_with('#') {
            continue;
        }
        if let Some(rest) = line.strip_prefix("sp ").or_else(|| line.strip_prefix("mp ")) {
            let is_mp = line.starts_with("mp ");
            let parts: Vec<&str> = rest.split_whitespace().collect();
            let [name, kw, hash] = parts.as_slice() else {
                return Err(format!("{FILE}:{}: expected `<sp|mp> <session> key <sha256>`, got {line:?}", idx + 1));
            };
            if *kw != "key" || hash.len() != 64 || !hash.bytes().all(|b| b.is_ascii_hexdigit()) {
                return Err(format!("{FILE}:{}: invalid session key header {line:?}", idx + 1));
            }
            let map = if is_mp { &mut rec.mp } else { &mut rec.sp };
            if map.insert((*name).to_owned(), Entry { key: (*hash).to_owned(), lines: Vec::new() }).is_some() {
                return Err(format!("{FILE}:{}: duplicate session {name}", idx + 1));
            }
            current = Some((is_mp, (*name).to_owned()));
        } else {
            let Some((is_mp, name)) = &current else {
                return Err(format!("{FILE}:{}: hash line before any session header: {line:?}", idx + 1));
            };
            let map = if *is_mp { &mut rec.mp } else { &mut rec.sp };
            map.get_mut(name).unwrap().lines.push(line.to_owned());
        }
    }
    Ok(rec)
}

/// Formats expected hashes in deterministic order: SP sessions in `sp_order`,
/// then MP sessions in `mp_order`.
pub fn format(sp: &[(String, Entry)], mp: &[(String, Entry)]) -> String {
    let mut out = String::from(HEADER);
    for (name, e) in sp {
        out.push('\n');
        out.push_str(&format!("sp {name} key {}\n", e.key));
        for l in &e.lines {
            out.push_str(l);
            out.push('\n');
        }
    }
    for (name, e) in mp {
        out.push('\n');
        out.push_str(&format!("mp {name} key {}\n", e.key));
        for l in &e.lines {
            out.push_str(l);
            out.push('\n');
        }
    }
    out
}

pub fn load(repo: &Path) -> Result<Recorded, String> {
    let path = repo.join(FILE);
    let text = std::fs::read_to_string(&path).map_err(|e| format!("{}: {e} (run `golden record` first)", path.display()))?;
    parse(&text)
}

/// Checks that `recorded` matches the current definitions and referenced files
/// of every selected session (and has no stale extra sessions when unfiltered).
/// Fails with a message instructing to re-run `golden record` rather than
/// reporting a misleading hash mismatch.
pub fn check_staleness(
    recorded: &Recorded,
    sp_selected: &[(&sessions::Session, String)],
    mp_selected: &[(String, String)],
    unfiltered_sp: bool,
    unfiltered_mp: bool,
) -> Result<(), String> {
    let mut problems = Vec::new();
    for (s, key) in sp_selected {
        match recorded.sp.get(&s.name) {
            None => problems.push(format!("sp/{}: missing from {FILE}", s.name)),
            Some(e) if e.key != *key => problems.push(format!(
                "sp/{}: session definition or save changed since {FILE} was recorded (recorded {}, now {key})",
                s.name, e.key
            )),
            Some(_) => {}
        }
    }
    for (name, key) in mp_selected {
        match recorded.mp.get(name) {
            None => problems.push(format!("mp/{name}: missing from {FILE}")),
            Some(e) if e.key != *key => problems.push(format!(
                "mp/{name}: session definition or save changed since {FILE} was recorded (recorded {}, now {key})",
                e.key
            )),
            Some(_) => {}
        }
    }
    if unfiltered_sp {
        for name in recorded.sp.keys() {
            if !sp_selected.iter().any(|(s, _)| &s.name == name) {
                problems.push(format!("sp/{name}: present in {FILE} but no longer in {}", sessions::FILE));
            }
        }
    }
    if unfiltered_mp {
        for name in recorded.mp.keys() {
            if !mp_selected.iter().any(|(n, _)| n == name) {
                problems.push(format!("mp/{name}: present in {FILE} but no longer in tools/tests/mp-sessions.txt"));
            }
        }
    }
    if problems.is_empty() {
        Ok(())
    } else {
        Err(format!(
            "{FILE} is stale ({} session(s)); re-run `golden record` to update it:\n  {}",
            problems.len(),
            problems.join("\n  ")
        ))
    }
}

/// Compares one session's expected portable hash lines against what a build
/// produced, naming the session and step on the first/every mismatch.
pub fn compare_session(kind: &str, name: &str, expected: &[String], actual: &[String]) -> Option<String> {
    if expected == actual {
        return None;
    }
    let mut out = format!("{kind}/{name}: expected {} hash line(s), got {}:\n", expected.len(), actual.len());
    let total = expected.len().max(actual.len());
    for i in 0..total {
        let (e, a) = (expected.get(i), actual.get(i));
        if e != a {
            out.push_str(&format!(
                "  step {} of {total}:\n    expected: {}\n    actual:   {}\n",
                i + 1,
                e.map_or("(none)", String::as_str),
                a.map_or("(none)", String::as_str),
            ));
        }
    }
    Some(out)
}

/// Whether `only` (or None for all) names a session of `kind` ("sp" or "mp"): by
/// its bare name, which picks both kinds, or as `<kind>/<name>`.
fn named(only: &Option<Vec<String>>, kind: &str, name: &str) -> bool {
    only.as_ref().is_none_or(|names| names.iter().any(|n| n == name || n.strip_prefix(kind).and_then(|r| r.strip_prefix('/')) == Some(name)))
}

/// Selects the SP and MP sessions matching `only` (or all when `only` is None).
/// Errors if a name in `only` matches neither SP nor MP sessions.
fn select<'a>(
    sp_all: &'a [sessions::Session],
    #[cfg(unix)] mp_all: &'a [mp::Session],
    sp_only: bool,
    mp_only: bool,
    only: &Option<Vec<String>>,
) -> Result<(Vec<&'a sessions::Session>, Vec<&'a mp::Session>), String> {
    if let Some(names) = only {
        for n in names {
            let one = Some(std::slice::from_ref(n).to_vec());
            let in_sp = !mp_only && sp_all.iter().any(|s| named(&one, "sp", &s.name));
            #[cfg(unix)]
            let in_mp = !sp_only && mp_all.iter().any(|s| named(&one, "mp", &s.name));
            #[cfg(not(unix))]
            let in_mp = false;
            if !in_sp && !in_mp {
                return Err(format!("no session {n}"));
            }
        }
    }
    let sp = if mp_only { Vec::new() } else { sp_all.iter().filter(|s| named(only, "sp", &s.name)).collect() };
    #[cfg(unix)]
    let mp = if sp_only { Vec::new() } else { mp_all.iter().filter(|s| named(only, "mp", &s.name)).collect() };
    Ok((sp, mp))
}

/// Validates staleness of `tools/tests/golden-hashes.txt` before taking the
/// heavy lock or launching any game.
#[cfg(unix)]
pub fn preflight(repo: &Path, sp_only: bool, mp_only: bool, only: &Option<Vec<String>>) -> Result<(), String> {
    let recorded = load(repo)?;
    let sp_all = sessions::load(repo)?;
    let mp_all = mp::load(repo)?;
    let (sp_chosen, mp_chosen) = select(&sp_all, &mp_all, sp_only, mp_only, only)?;
    let sp_keys: Vec<(&sessions::Session, String)> =
        sp_chosen.iter().map(|s| Ok((*s, key::session_key(s, repo)?))).collect::<Result<_, String>>()?;
    let mp_keys: Vec<(String, String)> =
        mp_chosen.iter().map(|s| Ok((s.name.clone(), key::mp_session_key(s, repo)?))).collect::<Result<_, String>>()?;
    check_staleness(&recorded, &sp_keys, &mp_keys, !mp_only && only.is_none(), !sp_only && only.is_none())
}

/// What a verification found: the sessions that matched, as `sp/<name>` and
/// `mp/<name>`, and how many did not.
#[derive(Debug, Default)]
pub struct Verdict {
    pub passed: Vec<String>,
    pub failed: usize,
}

/// The lines a multiplayer play left, or why it failed.
#[cfg(unix)]
fn mp_lines(name: &str, res: Result<Vec<play::Report>, String>) -> Result<Vec<String>, ()> {
    match res {
        Err(e) => {
            eprintln!("FAIL mp/{name}: {e}");
            Err(())
        }
        Ok(reports) => {
            let mut had_err = false;
            for e in reports.iter().filter_map(|r| r.error.as_ref()) {
                eprintln!("FAIL mp/{name}: {e}");
                had_err = true;
            }
            if had_err { Err(()) } else { Ok(mp::lines(&reports)) }
        }
    }
}

/// Plays the selected sessions on one build (`Civ3Remaster`) and checks every
/// machine-independent hash against `tools/tests/golden-hashes.txt`. The
/// multiplayer sessions play beside the single-player ones: they mostly wait on
/// their games' network timers.
#[cfg(unix)]
pub fn verify(build: &Path, sp_only: bool, mp_only: bool, only: &Option<Vec<String>>, base: &Options, first_failure: bool) -> Result<Verdict, String> {
    let recorded = load(&base.repo)?;
    let sp_all = sessions::load(&base.repo)?;
    let mp_all = mp::load(&base.repo)?;
    let (sp_chosen, mp_chosen) = select(&sp_all, &mp_all, sp_only, mp_only, only)?;
    let sp_keys: Vec<(&sessions::Session, String)> =
        sp_chosen.iter().map(|s| Ok((*s, key::session_key(s, &base.repo)?))).collect::<Result<_, String>>()?;
    let mp_keys: Vec<(String, String)> =
        mp_chosen.iter().map(|s| Ok((s.name.clone(), key::mp_session_key(s, &base.repo)?))).collect::<Result<_, String>>()?;
    check_staleness(&recorded, &sp_keys, &mp_keys, !mp_only && only.is_none(), !sp_only && only.is_none())?;

    let exe = build.join(check::ON);
    let o = Options { unset: true, memory: false, ..base.clone() };
    let jobs: Vec<Job> = sp_chosen.iter().map(|s| Job { exe: &exe, session: s, options: &o, tag: String::new() }).collect();
    let plays: Vec<mp::Play> = mp_chosen
        .iter()
        .map(|s| mp::Play { paired: false, session: s, exes: vec![exe.clone(); s.games], tag: String::new() })
        .collect();
    // Sessions of both kinds may share a name, and so a folder: the multiplayer
    // ones play in a folder of their own.
    let mp_opts = Options { work: base.work.join("mp"), ..base.clone() };
    std::fs::create_dir_all(&mp_opts.work).map_err(|e| format!("{}: {e}", mp_opts.work.display()))?;
    let (sp_reports, mp_results) = std::thread::scope(|scope| {
        let mp = scope.spawn(|| if plays.is_empty() { Vec::new() } else { mp::play_all(&plays, &mp_opts, base.jobs) });
        let sp = if jobs.is_empty() {
            Vec::new()
        } else {
            play::all_until(&jobs, o.jobs, |i, r| {
                first_failure && r.error.is_none() && portable_lines(&r.lines) != recorded.sp[&sp_chosen[i].name].lines
            })
        };
        (sp, mp.join().expect("the multiplayer sessions don't panic"))
    });

    let mut verdict = Verdict::default();
    let mut total_lines = 0usize;
    let mut total_sessions = 0usize;
    for (s, r) in sp_chosen.iter().zip(&sp_reports) {
        let Some(r) = r else { continue };
        total_sessions += 1;
        if let Some(e) = &r.error {
            eprintln!("FAIL sp/{}: {e}", s.name);
            verdict.failed += 1;
            continue;
        }
        let actual = portable_lines(&r.lines);
        total_lines += actual.len();
        if let Some(msg) = compare_session("sp", &s.name, &recorded.sp[&s.name].lines, &actual) {
            eprint!("FAIL {msg}");
            verdict.failed += 1;
        } else {
            verdict.passed.push(format!("sp/{}", s.name));
        }
    }
    for (s, res) in mp_chosen.iter().zip(mp_results) {
        total_sessions += 1;
        let Ok(lines) = mp_lines(&s.name, res) else {
            verdict.failed += 1;
            continue;
        };
        let actual = portable_lines(&lines);
        total_lines += actual.len();
        if let Some(msg) = compare_session("mp", &s.name, &recorded.mp[&s.name].lines, &actual) {
            eprint!("FAIL {msg}");
            verdict.failed += 1;
        } else {
            verdict.passed.push(format!("mp/{}", s.name));
        }
    }

    if verdict.failed == 0 {
        println!(
            "verify: {total_sessions} sessions matched ({} SP, {} MP, {total_lines} lines)",
            sp_chosen.len(),
            mp_chosen.len()
        );
    } else {
        eprintln!("verify: {} of {total_sessions} sessions failed", verdict.failed);
    }
    Ok(verdict)
}

fn snapshot_keys(repo: &Path) -> Result<(Vec<sessions::Session>, Vec<mp::Session>, Vec<(String, String)>, Vec<(String, String)>), String> {
    let sp_all = sessions::load(repo)?;
    let mp_all = mp::load(repo)?;
    let mut sp_keys = Vec::with_capacity(sp_all.len());
    for s in &sp_all {
        sp_keys.push((s.name.clone(), key::session_key(s, repo)?));
    }
    let mut mp_keys = Vec::with_capacity(mp_all.len());
    for s in &mp_all {
        mp_keys.push((s.name.clone(), key::mp_session_key(s, repo)?));
    }
    Ok((sp_all, mp_all, sp_keys, mp_keys))
}

/// Plays all single-player and multiplayer sessions on `build` (comparing
/// against `oracle` when given) and writes `tools/tests/golden-hashes.txt`
/// ONLY if every session passes and no session definition or input save
/// changed during playback.
#[cfg(unix)]
pub fn record(build: &Path, oracle: Option<&Path>, base: &Options) -> Result<(), String> {
    let (sp_all, mp_all, sp_keys_before, mp_keys_before) = snapshot_keys(&base.repo)?;
    let sp_refs: Vec<&sessions::Session> = sp_all.iter().collect();
    let mp_refs: Vec<&mp::Session> = mp_all.iter().collect();

    let (sp_by_name, mp_reports): (BTreeMap<String, Vec<String>>, BTreeMap<String, Vec<String>>) = if let Some(oracle) = oracle {
        let pairs = check::comparison_pairs(std::slice::from_ref(&build.to_path_buf()), Some(oracle))?;
        let sp_work = base.work.join("sp");
        std::fs::create_dir_all(&sp_work).map_err(|e| format!("{}: {e}", sp_work.display()))?;
        let sp_opts = Options { work: sp_work, ..base.clone() };
        let sp_outcome = check::run(&pairs[0], &sp_refs, &sp_opts, false, None)?;
        if sp_outcome.failed {
            return Err("golden check failed; refusing to write golden-hashes.txt".into());
        }
        let (mp_ok, mp_reports) = crate::mp_check_sessions(build, oracle, &mp_refs, &base.repo)?;
        if !mp_ok {
            return Err("golden mp check failed; refusing to write golden-hashes.txt".into());
        }
        let mut sp_map = BTreeMap::new();
        for (name, r) in sp_outcome.on_reports {
            if sp_map.insert(name.clone(), r.lines).is_some() {
                return Err(format!("sp/{name}: duplicate report"));
            }
        }
        (sp_map, mp_reports)
    } else {
        let exe = build.join(check::ON);
        let sp_work = base.work.join("sp");
        std::fs::create_dir_all(&sp_work).map_err(|e| format!("{}: {e}", sp_work.display()))?;
        let sp_opts = Options { work: sp_work, unset: true, memory: false, ..base.clone() };
        let jobs: Vec<Job> = sp_refs.iter().map(|s| Job { exe: &exe, session: s, options: &sp_opts, tag: String::new() }).collect();
        let plays: Vec<mp::Play> = mp_refs
            .iter()
            .map(|s| mp::Play { paired: false, session: s, exes: vec![exe.clone(); s.games], tag: String::new() })
            .collect();
        let mp_opts = Options { work: base.work.join("mp"), ..base.clone() };
        std::fs::create_dir_all(&mp_opts.work).map_err(|e| format!("{}: {e}", mp_opts.work.display()))?;
        let (sp_reports, mp_results) = std::thread::scope(|scope| {
            let mp = scope.spawn(|| mp::play_all(&plays, &mp_opts, base.jobs));
            let sp = play::all(&jobs, sp_opts.jobs);
            (sp, mp.join().expect("the multiplayer sessions don't panic"))
        });
        let mut sp_map = BTreeMap::new();
        let mut sp_failed = false;
        for (s, r) in sp_refs.iter().zip(sp_reports) {
            if let Some(e) = r.error {
                eprintln!("FAIL sp/{}: {e}", s.name);
                sp_failed = true;
            } else if sp_map.insert(s.name.clone(), r.lines).is_some() {
                return Err(format!("sp/{}: duplicate report", s.name));
            }
        }
        let mut mp_map = BTreeMap::new();
        let mut mp_failed = false;
        for (s, res) in mp_refs.iter().zip(mp_results) {
            match mp_lines(&s.name, res) {
                Ok(lines) => {
                    mp_map.insert(s.name.clone(), lines);
                }
                Err(()) => mp_failed = true,
            }
        }
        if sp_failed {
            return Err("single-player sessions failed; refusing to write golden-hashes.txt".into());
        }
        if mp_failed {
            return Err("multiplayer sessions failed; refusing to write golden-hashes.txt".into());
        }
        (sp_map, mp_map)
    };

    let (_, _, sp_keys_after, mp_keys_after) = snapshot_keys(&base.repo)?;
    if sp_keys_before != sp_keys_after || mp_keys_before != mp_keys_after {
        return Err("session definitions or input files changed during golden record; refusing to write golden-hashes.txt".into());
    }

    let mut sp_entries = Vec::with_capacity(sp_keys_before.len());
    for (name, key) in &sp_keys_before {
        let lines = sp_by_name.get(name).ok_or_else(|| format!("sp/{name}: missing report"))?;
        sp_entries.push((name.clone(), Entry { key: key.clone(), lines: portable_lines(lines) }));
    }
    let mut mp_entries = Vec::with_capacity(mp_keys_before.len());
    for (name, key) in &mp_keys_before {
        let lines = mp_reports.get(name).ok_or_else(|| format!("mp/{name}: missing report"))?;
        mp_entries.push((name.clone(), Entry { key: key.clone(), lines: portable_lines(lines) }));
    }

    let text = format(&sp_entries, &mp_entries);
    let dest = base.repo.join(FILE);
    let tmp = dest.with_extension("txt.tmp");
    std::fs::write(&tmp, text).map_err(|e| format!("{}: {e}", tmp.display()))?;
    std::fs::rename(&tmp, &dest).map_err(|e| format!("{}: {e}", dest.display()))?;
    let total_lines: usize =
        sp_entries.iter().chain(&mp_entries).map(|(_, e)| e.lines.len()).sum();
    println!(
        "recorded {} ({} SP, {} MP, {total_lines} lines)",
        dest.display(),
        sp_entries.len(),
        mp_entries.len()
    );
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn hex64(c: char) -> String {
        std::iter::repeat_n(c, 64).collect()
    }

    #[test]
    fn format_and_parse_round_trip() {
        let sp = vec![(
            "benchmark".to_owned(),
            Entry {
                key: hex64('a'),
                lines: vec![
                    "benchmark: value hash 1234".into(),
                    "benchmark: save abcd Conquests Autosave 1814 AD.SAV".into(),
                ],
            },
        )];
        let mp = vec![(
            "lan".to_owned(),
            Entry {
                key: hex64('b'),
                lines: vec!["lan/a: value hash 5678".into(), "lan/b: value hash 9abc".into()],
            },
        )];
        let text = format(&sp, &mp);
        let parsed = parse(&text).unwrap();
        assert_eq!(parsed.sp["benchmark"], sp[0].1);
        assert_eq!(parsed.mp["lan"], mp[0].1);
    }

    #[test]
    fn filters_out_screen_and_state_hashes() {
        let raw = vec![
            "s: state hash 0000".into(),
            "s: value hash 1111".into(),
            "s: screen hash 2222".into(),
            "s: save 3333 auto.SAV".into(),
            "s: file 4444 HighScores.cv3".into(),
        ];
        assert_eq!(
            portable_lines(&raw),
            vec!["s: value hash 1111", "s: save 3333 auto.SAV", "s: file 4444 HighScores.cv3"]
        );
    }

    #[test]
    fn detects_stale_missing_and_removed_sessions() {
        let mut rec = Recorded::default();
        rec.sp.insert("a".into(), Entry { key: hex64('1'), lines: vec![] });
        rec.sp.insert("gone".into(), Entry { key: hex64('2'), lines: vec![] });
        let sa = sessions::Session { name: "a".into(), ..sessions::Session::default() };
        let sb = sessions::Session { name: "b".into(), ..sessions::Session::default() };
        let err = check_staleness(
            &rec,
            &[(&sa, hex64('9')), (&sb, hex64('3'))],
            &[],
            true,
            true,
        )
        .unwrap_err();
        assert!(err.contains("sp/a: session definition or save changed"), "{err}");
        assert!(err.contains("sp/b: missing"), "{err}");
        assert!(err.contains("sp/gone: present"), "{err}");
        assert!(err.contains("golden record"), "{err}");
    }

    #[test]
    fn compare_session_names_exact_step_on_mismatch() {
        let exp = vec!["s: value hash aaa".into(), "s: value hash bbb".into()];
        let act = vec!["s: value hash aaa".into(), "s: value hash ccc".into()];
        let msg = compare_session("sp", "s", &exp, &act).unwrap();
        assert!(msg.contains("sp/s:") && msg.contains("step 2 of 2") && msg.contains("bbb") && msg.contains("ccc"), "{msg}");
        assert!(compare_session("sp", "s", &exp, &exp).is_none());
    }
}
