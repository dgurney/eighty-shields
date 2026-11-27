//! Measures the recorded-expectation gate on the differential self-check's
//! planted changes. Only a disposable git archive receives the edits.

pub mod plants;

use plants::{Code, PLANTS, Plant};
use crate::{heavy, mp, sessions, usage};
use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::fs::{self, File};
use std::os::unix::process::ExitStatusExt;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::Duration;

const USAGE: &str = "usage: mutations <new scratch directory> [--from=PLANT] [<function> ...]";

struct Replay {
    name: String,
    multiplayer: bool,
    length: usize,
}

fn covered_functions(path: &Path) -> Result<Vec<String>, String> {
    let data = fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    Ok(data.lines().filter_map(|line| {
        let mut f = line.split('\t');
        if f.next()? != "function" {
            return None;
        }
        f.nth(3).map(str::to_owned)
    }).collect())
}

fn coverage(repo: &Path, dir: &Path) -> Result<(HashMap<String, Vec<Replay>>, Vec<Replay>), String> {
    let mut interrupted = Vec::new();
    let mut by_function: HashMap<String, Vec<Replay>> = HashMap::new();
    let mut add = |name: String, multiplayer, length, functions: BTreeSet<String>| {
        for function in functions {
            by_function.entry(function).or_default().push(Replay { name: name.clone(), multiplayer, length });
        }
    };
    for session in sessions::load(repo)? {
        let path = dir.join("sp").join(format!("{}.tsv", session.name));
        let functions = covered_functions(&path)?.into_iter().collect();
        add(session.name, false, session.script.len(), functions);
    }
    for session in mp::load(repo)? {
        let killed: BTreeSet<_> = mp::steps(&session.script, session.games)?.into_iter().filter_map(|step| {
            if let mp::Step::Kill(game) = step { Some(game) } else { None }
        }).collect();
        let mut functions = BTreeSet::new();
        for game in 0..session.games {
            let letter = char::from(b'a' + game as u8);
            let path = dir.join("mp").join(format!("{}-{letter}.tsv", session.name));
            if !path.is_file() && killed.contains(&game) {
                // A killed game cannot write coverage. Its session remains
                // a candidate for every plant.
                interrupted.push(Replay { name: session.name.clone(), multiplayer: true, length: session.script.len() });
                continue;
            }
            functions.extend(covered_functions(&path)?);
        }
        add(session.name, true, session.script.len(), functions);
    }
    interrupted.dedup_by(|a, b| a.name == b.name);
    Ok((by_function, interrupted))
}

fn snapshot(repo: &Path, src: &Path) -> Result<String, String> {
    let head = Command::new("git").current_dir(repo).args(["rev-parse", "--verify", "HEAD"]).output()
        .map_err(|e| e.to_string())?;
    if !head.status.success() {
        return Err("could not resolve HEAD in the source checkout".into());
    }
    let head = String::from_utf8_lossy(&head.stdout);
    let head = head.trim();
    fs::create_dir(src).map_err(|e| format!("{}: {e}", src.display()))?;
    let mut archive = Command::new("git").current_dir(repo).args(["archive", head])
        .stdout(Stdio::piped()).spawn().map_err(|e| e.to_string())?;
    let status = Command::new("tar").args(["-x", "-C"]).arg(src)
        .stdin(archive.stdout.take().unwrap()).status().map_err(|e| e.to_string())?;
    if !archive.wait().map_err(|e| e.to_string())?.success() || !status.success() {
        return Err("could not archive HEAD into the scratch tree".into());
    }
    Ok(head.to_owned())
}

fn log_run(cmd: &mut Command, log: &Path, limit: Option<Duration>) -> Result<i32, String> {
    let file = File::create(log).map_err(|e| format!("{}: {e}", log.display()))?;
    let stderr = file.try_clone().map_err(|e| e.to_string())?;
    cmd.stdout(file).stderr(stderr);
    let (status, timed_out) = usage::status(cmd, "mutation", limit).map_err(|e| format!("{cmd:?}: {e}"))?;
    if timed_out {
        return Ok(124);
    }
    Ok(status.code().unwrap_or_else(|| -status.signal().unwrap_or(0)))
}

struct Patch {
    path: PathBuf,
    original: String,
}

impl Patch {
    fn apply(src: &Path, plant: &Plant) -> Result<Self, String> {
        let Code::File(file, edits) = plant.code;
        let path = if file.starts_with("jgl/") { src.join(file) } else { src.join("civ3").join(file) };
        let original = fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))?;
        let mut changed = original.clone();
        for &(old, new, count) in edits {
            if changed.matches(old).count() != count {
                return Err(format!("{}: patch no longer matches {:?}", path.display(), old));
            }
            changed = changed.replace(old, new);
        }
        fs::write(&path, changed).map_err(|e| format!("{}: {e}", path.display()))?;
        Ok(Self { path, original })
    }

    fn restore(&self) -> Result<(), String> {
        fs::write(&self.path, &self.original).map_err(|e| format!("{}: {e}", self.path.display()))
    }

    fn affected<'a>(&'a self, plant: &'a Plant) -> BTreeSet<&'a str> {
        // A changed helper can affect multiple entries in the same source,
        // as the PCX run-length check affects both 8- and 16-bit decoders.
        let adapters = regex::Regex::new(r"(?m)^\s*(?:CIV3|JGL)_[A-Z_]+\(\s*(\w+)").unwrap();
        adapters.captures_iter(&self.original).map(|m| m.get(1).unwrap().as_str())
            .chain([plant.name]).collect()
    }
}

struct Run {
    src: PathBuf,
    build: PathBuf,
    game: PathBuf,
    exe: PathBuf,
    revision: String,
}

impl Run {
    fn build(&self, log: &Path) -> Result<bool, String> {
        let mut ninja = Command::new("cmake");
        ninja.arg("--build").arg(&self.build).arg("--parallel").arg(heavy::jobs().to_string())
            .args(["--target", "Civ3Remaster", "rule_tests"]);
        Ok(log_run(&mut ninja, log, None)? == 0)
    }

    fn rules(&self, args: &[&str], log: &Path, counts: Option<&Path>) -> Result<bool, String> {
        let mut cmd = Command::new(self.build.join("rule_tests"));
        cmd.arg("--repo").arg(&self.src).arg("--game-dir").arg(&self.game).args(args)
            .env("CIV3R_RULE_FIRST_FAILURE", "1");
        if let Some(counts) = counts {
            cmd.env("CIV3R_COVERAGE", counts);
        } else {
            cmd.env_remove("CIV3R_COVERAGE");
        }
        // CTest gives each rule group ten minutes.
        let status = log_run(&mut cmd, log, Some(Duration::from_secs(600)))?;
        if status == 0 {
            return Ok(true);
        }
        if crate::play::fault_signal(-status) {
            let retry = log.with_extension("retry.log");
            if log_run(&mut cmd, &retry, Some(Duration::from_secs(600)))? == status {
                return Ok(false);
            }
        }
        let trace = fs::read_to_string(log).map_err(|e| format!("{}: {e}", log.display()))?;
        if status == 1 && rule_cases_failed(&trace) {
            return Ok(false);
        }
        Err(format!("rule tests exited {status} before reporting a verdict, see {}", log.display()))
    }

    fn rule_groups(&self) -> Result<BTreeMap<String, BTreeSet<String>>, String> {
        let output = Command::new(self.build.join("rule_tests")).arg("--list").output().map_err(|e| e.to_string())?;
        if !output.status.success() || output.stdout.is_empty() {
            return Err("could not list rule test groups".into());
        }
        let mut groups = BTreeMap::<_, BTreeSet<_>>::new();
        for line in String::from_utf8_lossy(&output.stdout).lines() {
            let mut fields = line.split_whitespace();
            if let (Some(group), Some(function)) = (fields.next(), fields.next()) {
                groups.entry(group.to_owned()).or_default().insert(function.to_owned());
            }
        }
        Ok(groups)
    }

    fn golden(&self, kind: &str, filters: &[String], log: &Path, counts: Option<&Path>) -> Result<bool, String> {
        let mut cmd = Command::new(&self.exe);
        if filters.iter().any(|arg| arg == "--mp-only") {
            // An archive has no Git metadata. All peers run the same planted build.
            cmd.env("CIV3R_NET_BUILD_KEY", &self.revision);
        }
        cmd.env("CIV3_REPO", &self.src).env("CIV3_DIR", &self.game)
            .args(["golden", kind, "--no-build"]).args(filters).arg(&self.build);
        if let Some(counts) = counts {
            cmd.env("COVERAGE_DIR", counts);
        }
        match log_run(&mut cmd, log, None)? {
            0 => Ok(true),
            1 => Ok(false),
            rc => Err(format!("golden {kind} exited {rc}, see {}", log.display())),
        }
    }

    fn check_sessions(&self, filters: &[String], log: &Path) -> Result<Option<String>, String> {
        if self.golden("verify", filters, log, None)? {
            return Ok(None);
        }
        let initial = fs::read_to_string(log).map_err(|e| e.to_string())?;
        if let Some(session) = replay_failure(&initial, None) {
            return Ok(Some(session.to_owned()));
        }
        // Count other game failures only when the same replay reports them twice.
        let retry = log.with_extension("retry.log");
        if self.golden("verify", filters, &retry, None)? {
            return Ok(None);
        }
        let repeated = fs::read_to_string(&retry).map_err(|e| e.to_string())?;
        let session = replay_failure(&repeated, Some(&initial))
            .ok_or_else(|| format!("playback failed, see {}", retry.display()))?;
        Ok(Some(session.to_owned()))
    }

    fn check_replays(&self, log: &Path, prefix: &str, replays: &[&Replay]) -> Result<Option<String>, String> {
        let mut incomplete = None;
        for (multiplayer, kind) in [(false, "sp"), (true, "mp")] {
            let names: Vec<_> = replays.iter().filter(|s| s.multiplayer == multiplayer)
                .map(|s| s.name.as_str()).collect();
            // Single-player verification shares fixture prefixes across the selection and
            // stops starting work after a hash mismatch. In MP a running batch finishes.
            let batch_size = if multiplayer { heavy::jobs() } else { names.len().max(1) };
            for (batch, names) in names.chunks(batch_size).enumerate() {
                heavy::stop_if_draining("mutation sessions");
                let mut filters = vec![format!("--{kind}-only"), format!("--sessions={}", names.join(","))];
                if !multiplayer {
                    filters.push("--first-failure".into());
                }
                let result = self.check_sessions(&filters, &log.join(format!("{prefix}{kind}-{batch}.log")));
                if let Some(session) = observe_check(result, &mut incomplete) {
                    return Ok(Some(session));
                }
            }
        }
        incomplete.map_or(Ok(None), Err)
    }

    fn check_groups(&self, groups: &[&String], log: &Path, incomplete: &mut Option<String>) -> Option<String> {
        for batch in groups.chunks(heavy::jobs()) {
            heavy::stop_if_draining("mutation rule tests");
            let results = std::thread::scope(|scope| {
                let workers: Vec<_> = batch.iter().map(|&group| scope.spawn(move || {
                    let result = self.rules(&["--group", group], &log.join(format!("rules-{group}.log")), None);
                    (group, result)
                })).collect();
                workers.into_iter().map(|worker| worker.join().expect("rule test runner panicked")).collect::<Vec<_>>()
            });
            for (group, result) in results {
                let result = result.map(|passed| (!passed).then(|| format!("rule/{group}")));
                if let Some(verdict) = observe_check(result, incomplete) {
                    return Some(verdict);
                }
            }
        }
        None
    }

    fn check(&self, log: &Path, plant: &Plant, affected: &BTreeSet<&str>, selected: &Targets) -> Result<String, String> {
        fs::create_dir(log).map_err(|e| format!("{}: {e}", log.display()))?;
        if !self.build(&log.join("build.log"))? {
            return Err(format!("mutation build failed, see {}", log.display()));
        }
        let mut incomplete = None;
        if !plant.fails {
            let groups: Vec<_> = selected.registrations.keys().collect();
            if let Some(verdict) = self.check_groups(&groups, log, &mut incomplete) {
                return Ok(verdict);
            }
            for kind in ["sp", "mp"] {
                let filters = [format!("--{kind}-only")];
                let result = self.check_sessions(&filters, &log.join(format!("sessions-{kind}.log")));
                if let Some(session) = observe_check(result, &mut incomplete) {
                    return Ok(session);
                }
            }
        } else {
            // Check cases registered for the named function before loading
            // every other fixture in its group. The complete groups below
            // still cover calls reached through other case registrations.
            let filter = format!("/{}/", plant.name);
            for (group, functions) in &selected.registrations {
                if !functions.contains(plant.name) {
                    continue;
                }
                heavy::stop_if_draining("mutation named rule tests");
                let args = ["--group", group, "--filter", &filter];
                let result = self.rules(&args, &log.join(format!("named-{group}.log")), None)
                    .map(|passed| (!passed).then(|| format!("rule/{group}")));
                if let Some(verdict) = observe_check(result, &mut incomplete) {
                    return Ok(verdict);
                }
            }

            // A short replay that reached the exact entry can give a verdict before
            // loading every rule fixture and replay that uses the changed file.
            let mut entry_replays: Vec<_> = selected.sessions.get(plant.name).into_iter().flatten().collect();
            entry_replays.sort_by(|a, b| (a.length, &a.name).cmp(&(b.length, &b.name)));
            entry_replays.truncate(heavy::jobs());
            match self.check_replays(log, "entry-", &entry_replays) {
                Ok(Some(session)) => return Ok(session),
                Ok(None) => {}
                Err(error) => {
                    eprintln!("{}: initial replay could not finish: {error}", plant.name);
                    entry_replays.clear();
                }
            }

            let groups: BTreeSet<_> = affected.iter().flat_map(|name| selected.rules.get(*name).into_iter().flatten()).collect();
            let groups: Vec<_> = groups.into_iter().collect();
            if let Some(verdict) = self.check_groups(&groups, log, &mut incomplete) {
                return Ok(verdict);
            }

            let mut ordered: Vec<_> = affected.iter().flat_map(|name| selected.sessions.get(*name).into_iter().flatten())
                .chain(&selected.interrupted).collect();
            ordered.sort_by(|a, b| (a.length, &a.name).cmp(&(b.length, &b.name)));
            let mut seen: BTreeSet<_> = entry_replays.iter().map(|s| (s.multiplayer, &s.name)).collect();
            ordered.retain(|s| seen.insert((s.multiplayer, &s.name)));
            if let Some(session) = observe_check(self.check_replays(log, "", &ordered), &mut incomplete) {
                return Ok(session);
            }
        }
        let roundtrip = log.join("roundtrip.log");
        if !self.golden("roundtrip", &[], &roundtrip, None)? {
            let trace = fs::read_to_string(&roundtrip).map_err(|e| e.to_string())?;
            if saves_differ(&trace) {
                return Ok("save round trip".into());
            }
            return Err(format!("save round trips could not finish, see {}", roundtrip.display()));
        }
        incomplete.map_or_else(|| Ok("none".into()), Err)
    }
}

fn observe_check(result: Result<Option<String>, String>, incomplete: &mut Option<String>) -> Option<String> {
    match result {
        Ok(verdict) => verdict,
        Err(error) => {
            eprintln!("{error}");
            incomplete.get_or_insert(error);
            None
        }
    }
}

struct Targets {
    registrations: BTreeMap<String, BTreeSet<String>>,
    rules: HashMap<String, Vec<String>>,
    sessions: HashMap<String, Vec<Replay>>,
    interrupted: Vec<Replay>,
}

fn replay_failures(trace: &str) -> impl Iterator<Item = (&str, &str)> {
    trace.lines().filter_map(|line| line.strip_prefix("FAIL "))
        .filter_map(|line| line.split_once(": "))
        .filter(|(session, _)| session.starts_with("sp/") || session.starts_with("mp/"))
}

fn replay_failure<'a>(trace: &'a str, previous: Option<&str>) -> Option<&'a str> {
    for (session, detail) in replay_failures(trace) {
        if detail.starts_with("expected ") && detail.contains(" hash line(s), got ") {
            return Some(session);
        }
        if (detail.starts_with("game fault: ") || detail.starts_with("game output differs: ")) &&
            previous.is_some_and(|log| replay_failures(log).any(|failure| failure == (session, detail))) {
            return Some(session);
        }
    }
    None
}

fn rule_cases_failed(trace: &str) -> bool {
    trace.lines().any(|line| line.strip_prefix("rule_tests: ")
        .and_then(|summary| summary.strip_suffix(" cases failed"))
        .and_then(|counts| counts.split_once(" of "))
        .is_some_and(|(failed, checked)| {
            failed.parse::<usize>().is_ok_and(|n| n > 0) && checked.parse::<usize>().is_ok()
        }))
}

fn saves_differ(trace: &str) -> bool {
    trace.lines().any(|line| line.starts_with("FAIL ") && line.ends_with(": saved data differs"))
}

fn measure(repo: &Path, work: &Path, first: usize, functions: &[String]) -> Result<bool, String> {
    for name in functions {
        if !PLANTS.iter().any(|plant| plant.name == name) {
            return Err(format!("no plant for {name}"));
        }
    }
    let selected = PLANTS.iter().enumerate().skip(first - 1).filter(|(_, plant)| {
        functions.is_empty() || functions.iter().any(|name| plant.name == name)
    });
    fs::create_dir(work).map_err(|e| format!("{}: {e}", work.display()))?;
    let src = work.join("src");
    let head = snapshot(repo, &src)?;
    let game = std::env::var_os("CIV3_DIR").map_or_else(|| repo.join("game_gog"), Into::into);
    let game = game.canonicalize().map_err(|e| format!("{}: {e}", game.display()))?;
    let run = Run {
        src, build: work.join("build"), game, revision: head.clone(), exe: std::env::current_exe().map_err(|e| e.to_string())?,
    };
    let counts = work.join("coverage");
    let sp = counts.join("sp");
    let mp = counts.join("mp");
    for dir in [&sp, &mp] {
        fs::create_dir_all(dir).map_err(|e| format!("{}: {e}", dir.display()))?;
    }
    let mut cmake = Command::new("cmake");
    cmake.arg("-S").arg(&run.src).arg("-B").arg(&run.build)
        .args(["-G", "Ninja", "-DCMAKE_BUILD_TYPE=RelWithDebInfo", "-DCIV3_WERROR=OFF",
            "-DCIV3_COVERAGE=ON", "-DCMAKE_CXX_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG", "-DCMAKE_C_FLAGS_RELWITHDEBINFO=-O2 -DNDEBUG"])
        .arg(format!("-DCIV3_DIR={}", run.game.display()));
    if log_run(&mut cmake, &work.join("configure.log"), None)? != 0 ||
        !run.build(&work.join("baseline-build.log"))? ||
        !run.golden("verify", &["--sp-only".into()], &work.join("baseline-sp.log"), Some(&sp))? ||
        !run.golden("verify", &["--mp-only".into()], &work.join("baseline-mp.log"), Some(&mp))? ||
        !run.golden("roundtrip", &[], &work.join("baseline-roundtrip.log"), None)?
    {
        return Err(format!("baseline failed, see {}", work.display()));
    }

    let (sessions, interrupted) = coverage(&run.src, &counts)?;
    let mut rules: HashMap<String, Vec<String>> = HashMap::new();
    let registrations = run.rule_groups()?;
    for group in registrations.keys() {
        let trace = counts.join(format!("rules-{group}.tsv"));
        if !run.rules(&["--group", group], &work.join(format!("baseline-rules-{group}.log")), Some(&trace))? {
            return Err(format!("baseline rule group {group} failed"));
        }
        // Native calls can bypass the adapter counters. A case whose recorded
        // expectation the group checked is also a candidate for its named rule.
        let recorded = run.src.join("civ3/test/rules/expected").join(format!("{group}.txt"));
        let cases = fs::read_to_string(&recorded).map_err(|e| format!("{}: {e}", recorded.display()))?;
        let mut functions: BTreeSet<_> = covered_functions(&trace)?.into_iter().collect();
        functions.extend(cases.lines().filter(|line| !line.starts_with('#'))
            .filter_map(|line| line.split_whitespace().nth(1)).map(str::to_owned));
        for function in functions {
            rules.entry(function).or_default().push(group.clone());
        }
    }
    let targets = Targets { registrations, rules, sessions, interrupted };
    println!("# commit {head}");
    println!("plant\tfunction\tchange\texpected failure\tfirst check");
    let mut missed = 0;
    let mut rejected_harmless = 0;
    let mut unmeasured = 0;
    for (index, plant) in selected {
        heavy::stop_if_draining("mutation checks");
        let log = work.join(format!("plant-{}", index + 1));
        let patch = Patch::apply(&run.src, plant)?;
        let checked = run.check(&log, plant, &patch.affected(plant), &targets);
        patch.restore()?;
        let outcome = match checked {
            Ok(caught) => {
                missed += usize::from(plant.fails && caught == "none");
                rejected_harmless += usize::from(!plant.fails && caught != "none");
                caught
            }
            Err(error) => {
                eprintln!("plant {} ({}): {error}", index + 1, plant.name);
                unmeasured += 1;
                "unmeasured".into()
            }
        };
        println!("{}\t{}\t{}\t{}\t{}", index + 1, plant.name, plant.bug, plant.fails, outcome);
    }
    eprintln!("missed bugs: {missed}, rejected harmless changes: {rejected_harmless}");
    if unmeasured != 0 {
        return Err(format!("{unmeasured} plants could not be measured"));
    }
    Ok(rejected_harmless == 0)
}

pub fn main(argv: &[String], repo: &Path) -> i32 {
    let Some((work, functions)) = argv.split_first() else {
        eprintln!("{USAGE}");
        return 2;
    };
    let (first, functions) = match functions.first().and_then(|arg| arg.strip_prefix("--from=")) {
        Some(value) => match value.parse::<usize>() {
            Ok(first) if (1..=PLANTS.len()).contains(&first) => (first, &functions[1..]),
            _ => {
                eprintln!("--from must name a plant from 1 to {}", PLANTS.len());
                return 2;
            }
        },
        None => (1, functions),
    };
    let work = std::path::absolute(work).unwrap();
    let lock = heavy::acquire("mutation checks", &[&work]);
    let result = measure(repo, &work, first, functions);
    heavy::release(lock);
    match result {
        Ok(all) => i32::from(!all),
        Err(e) => {
            eprintln!("{e}");
            2
        }
    }
}

#[cfg(test)]
mod tests {
    use super::{observe_check, replay_failure, rule_cases_failed, saves_differ};

    #[test]
    fn incomplete_checks_leave_other_verdicts_available() {
        let mut incomplete = None;
        assert_eq!(observe_check(Err("rule_tests timed out".into()), &mut incomplete), None);
        assert_eq!(observe_check(Ok(None), &mut incomplete), None);
        let verdict = observe_check(Ok(Some("mp/domestic_draft".into())), &mut incomplete);
        assert_eq!(verdict.as_deref(), Some("mp/domestic_draft"));
        assert_eq!(incomplete.as_deref(), Some("rule_tests timed out"));
    }

    #[test]
    fn distinguishes_repeatable_guest_faults_from_playback_failures() {
        let fault = "FAIL sp/doomstacked: game fault: guest access violation at guest address 00000004\n";
        let other_replay = "FAIL sp/pacific: game fault: guest access violation at guest address 00000004\n";
        let timeout = "FAIL sp/doomstacked: no answer before the session's limit\n";
        assert_eq!(replay_failure(fault, None), None);
        assert_eq!(replay_failure(fault, Some(timeout)), None);
        assert_eq!(replay_failure(fault, Some(other_replay)), None);
        assert_eq!(replay_failure(timeout, Some(timeout)), None);
        assert_eq!(replay_failure(fault, Some(fault)), Some("sp/doomstacked"));
        assert_eq!(replay_failure("FAIL mp/wide: expected 4 hash line(s), got 4:\n", None), Some("mp/wide"));
    }

    #[test]
    fn counts_missing_autosaves_from_a_completed_replay() {
        let missing = "FAIL sp/doomstacked: game output differs: doomstacked: expected 1 autosaves, found 0\n";
        assert_eq!(replay_failure(missing, None), None);
        assert_eq!(replay_failure(missing, Some(missing)), Some("sp/doomstacked"));
    }

    #[test]
    fn distinguishes_rule_failures_from_runner_failures() {
        assert!(rule_cases_failed("FAIL ai/city_assign_citizens\nrule_tests: 1 of 8 cases failed\n"));
        assert!(rule_cases_failed("rule_tests: 1 of 0 cases failed\n"));
        assert!(!rule_cases_failed("error: startup failed: missing scenario\n"));
        assert!(!rule_cases_failed("rule_tests: 142 cases passed across 1 group(s)\n"));
    }

    #[test]
    fn counts_save_differences_without_counting_playback_errors() {
        assert!(saves_differ("FAIL coastal_game: saved data differs\nSave record CITY changed\n"));
        assert!(!saves_differ("FAIL coastal_game: playback timed out\nroundtrip: 1 of 67 saves failed\n"));
    }
}
