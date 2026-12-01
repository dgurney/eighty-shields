//! Multiplayer harness: plays sessions of two or more games on this machine
//! that play one network game together (platform/net.h), and compares what each game
//! left between builds, as `golden check` does for one game.
//!
//! The games run in deterministic mode, each with its own overlay and control
//! socket. A game stops between the steps it is sent,
//! sees only what the others sent before its step began, and answers a step only once
//! what it sent has reached the other games' transports (platform/host/net.h). The
//! harness sends one step to one game at a time and waits for its answer, so a
//! session's outcome depends on its steps alone, never on how the processes and
//! sockets were scheduled.
//!
//! The sessions are in tools/tests/mp-sessions.txt, whose head says their format.
//! `golden mp` plays them with one executable for every game (or another for a game,
//! `--game=b:<executable>`, for one built for another machine) and prints each game's
//! hashes and saves; `golden mp check` plays each three times, every game with
//! hand-written code, every game without, and the host with and the others without
//! (which shows that the two builds speak the same protocol), and compares them.

use crate::control::{Lines, Read1, connect};
use crate::heavy;
use crate::play::{Options, Report, fault_signal, guest_fault, remove_instance_lock};
use std::os::unix::process::ExitStatusExt;
use crate::save;
use crate::sessions;
use std::os::unix::net::SocketAddr;
use std::os::unix::process::CommandExt;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, Stdio};
use std::sync::Mutex;
use std::time::{Duration, Instant};

pub const FILE: &str = "tools/tests/mp-sessions.txt";


#[derive(Clone, Debug, Default)]
pub struct Session {
    pub name: String,
    /// Its games, a, b, c and so on; a hosts.
    pub games: usize,
    /// The value and screen hashes that each game takes.
    pub hashes: Vec<usize>,
    /// The saves that each game makes through the Save dialog.
    pub saved: Vec<usize>,
    /// The saves a game's Saves folder starts with, from the repository: (game, path).
    pub saves: Vec<(usize, String)>,
    /// What a game's environment has besides the harness's: (game, name, value).
    pub env: Vec<(usize, String, String)>,
    /// What a game's log must say: (game, text).
    pub says: Vec<(usize, String)>,
    pub script: String,
    pub args: Vec<(String, String)>,
}

/// A step of a session: one of a game's (`a: click 1 2`), or the harness's.
#[derive(Clone, Debug, PartialEq)]
pub enum Step {
    Game(usize, String),
    /// Ends the game's process without a word, as a machine whose network goes.
    Kill(usize),
    /// Lets the game run, a step of 300 ms at a time and the others in turn, until it
    /// ends of itself: the player quit it. A host that quits while its message
    /// processor waits for another machine's step ends only once that wait gives
    /// the machine up, 60 s after its last reply (0x0046e900), so the game has
    /// twice that.
    Exit(usize),
}

fn letter(g: usize) -> char {
    (b'a' + g as u8) as char
}

fn game_of(c: char, games: usize) -> Result<usize, String> {
    let g = (c as usize).wrapping_sub('a' as usize);
    if g < games { Ok(g) } else { Err(format!("no game {c}: the session has {games}")) }
}

/// The steps of a script: `;`-separated, a step that begins with `<games>:` sends it
/// and the steps after it to those games, each in turn.
pub fn steps(script: &str, games: usize) -> Result<Vec<Step>, String> {
    let mut out = Vec::new();
    let mut to: Vec<usize> = vec![0];
    for raw in script.split(';') {
        let mut text = raw.trim();
        if let Some((who, rest)) = text.split_once(':')
            && !who.is_empty()
            && who.chars().all(|c| c.is_ascii_lowercase())
            && !who.contains(' ')
        {
            to = who.chars().map(|c| game_of(c, games)).collect::<Result<_, _>>()?;
            text = rest.trim();
        }
        if text.is_empty() {
            continue;
        }
        for (word, make) in [("kill ", Step::Kill as fn(usize) -> Step), ("exit ", Step::Exit)] {
            if let Some(who) = text.strip_prefix(word) {
                let mut chars = who.trim().chars();
                let (Some(c), None) = (chars.next(), chars.next()) else { return Err(format!("{word}takes one game: {text}")) };
                out.push(make(game_of(c, games)?));
                text = "";
            }
        }
        if text.is_empty() {
            continue;
        }
        for g in &to {
            out.push(Step::Game(*g, text.to_owned()));
        }
    }
    Ok(out)
}

const KEYS: [&str; 7] = ["games", "hashes", "saved", "save", "env", "says", "script"];

fn args(text: &str) -> Vec<(&str, &str)> {
    let mut starts: Vec<(usize, &str)> = Vec::new();
    for key in KEYS {
        let mark = format!("{key}=");
        let mut from = 0;
        while let Some(k) = text[from..].find(&mark) {
            let at = from + k;
            if (at == 0 || text.as_bytes()[at - 1] == b' ') && starts.iter().all(|(s, n)| *n != "script" || at < *s) {
                starts.push((at, key));
            }
            from = at + mark.len();
        }
    }
    starts.sort();
    if let Some(k) = starts.iter().position(|(_, n)| *n == "script") {
        starts.truncate(k + 1);
    }
    let mut out = Vec::new();
    for (k, (at, key)) in starts.iter().enumerate() {
        let end = starts.get(k + 1).map_or(text.len(), |n| n.0);
        out.push((*key, text[at + key.len() + 1..end].trim_end()));
    }
    out
}

/// `a:1 b:2` as each game's number.
fn per_game(value: &str, games: usize, what: &str) -> Result<Vec<usize>, String> {
    let mut out = vec![0; games];
    for w in value.split_whitespace() {
        let (g, n) = w.split_once(':').ok_or_else(|| format!("{what} takes <game>:<count>, not {w}"))?;
        let mut cs = g.chars();
        let (Some(c), None) = (cs.next(), cs.next()) else { return Err(format!("{what}: {g} is no game")) };
        out[game_of(c, games)?] = n.parse().map_err(|_| format!("{what}: {n} is no number"))?;
    }
    Ok(out)
}

/// `<game>:<text>` up to the next one, for `says` and `env`.
fn game_texts(value: &str, games: usize) -> Result<Vec<(usize, String)>, String> {
    let mut out = Vec::new();
    for part in value.split(" | ") {
        let (g, text) = part.split_once(':').ok_or_else(|| format!("{part}: <game>:<text>"))?;
        let mut cs = g.trim().chars();
        let (Some(c), None) = (cs.next(), cs.next()) else { return Err(format!("{g} is no game")) };
        out.push((game_of(c, games)?, text.to_owned()));
    }
    Ok(out)
}

fn session(names: &sessions::Expander, line: &str) -> Result<Session, String> {
    let (name, rest) = line.split_once(' ').ok_or("a session needs its arguments")?;
    let mut s = Session { name: name.to_owned(), ..Session::default() };
    let list = args(rest);
    let games = list.iter().find(|(k, _)| *k == "games").ok_or("a session says how many games it has")?.1;
    s.games = games.parse().map_err(|_| "games takes a number")?;
    if !(2..=8).contains(&s.games) {
        return Err("a session has 2 to 8 games".to_owned());
    }
    s.hashes = vec![0; s.games];
    s.saved = vec![0; s.games];
    for (key, value) in list {
        let value = names.expand(value)?;
        match key {
            "games" => {}
            "hashes" => s.hashes = per_game(&value, s.games, key)?,
            "saved" => s.saved = per_game(&value, s.games, key)?,
            "env" => {
                for (g, text) in game_texts(&value, s.games)? {
                    let (k, v) = text.split_once('=').ok_or_else(|| format!("env: {text} is no NAME=value"))?;
                    s.env.push((g, k.to_owned(), v.to_owned()));
                }
            }
            "says" => s.says = game_texts(&value, s.games)?,
            "save" => s.saves = game_texts(&value, s.games)?,
            _ => s.script = value.clone(),
        }
        s.args.push((key.to_owned(), value));
    }
    steps(&s.script, s.games)?;
    Ok(s)
}

pub fn parse(text: &str) -> Result<Vec<Session>, String> {
    sessions::read(text, FILE, session)
}

pub fn load(repo: &Path) -> Result<Vec<Session>, String> {
    let path = repo.join(FILE);
    let text = std::fs::read_to_string(&path).map_err(|e| format!("{}: {e}", path.display()))?;
    parse(&text)
}

/// A play of a session: the executable of each game.
pub struct Play<'a> {
    pub paired: bool,
    pub session: &'a Session,
    pub exes: Vec<PathBuf>,
    /// Tells plays of one session apart, in its folder's name and its report.
    pub tag: String,
}

struct Game {
    child: Child,
    lines: Option<Lines>,
    log: PathBuf,
    overlay: PathBuf,
    ended: bool,
}

fn io<T>(path: &Path, r: std::io::Result<T>) -> Result<T, String> {
    r.map_err(|e| format!("{}: {e}", path.display()))
}

fn tail(path: &Path) -> String {
    let text = String::from_utf8_lossy(&std::fs::read(path).unwrap_or_default()).into_owned();
    let lines: Vec<&str> = text.lines().collect();
    lines[lines.len().saturating_sub(15)..].join("\n")
}

/// Where a play's control sockets live: Unix socket paths are limited in length
/// (103 bytes on macOS), and the session's folder may be deep.
fn sockets(ports: &Ports) -> PathBuf {
    std::env::temp_dir().join(format!("civ3mp-{}-{}", std::process::id(), ports.base))
}

/// How many ports a play's games search from its base (CIV3R_NET_PORT): the game
/// tries 16 (platform/src/net/net_node.h, kPorts), and a block keeps room past them.
const BLOCK: u16 = 32;
/// Above the network test's windows (platform/test/net_test.cpp, 10000..19999)
/// and below Linux's default ephemeral range (32768..60999) and macOS/Windows's
/// (49152..65535), so ephemeral sockets (including concurrent games' joiners and
/// wakers) never claim a port inside a play's block before its host binds it.
const FIRST_PORT: u16 = 20000;
const PORT_LIMIT: u16 = 32768;
const BLOCKS: u16 = (PORT_LIMIT - FIRST_PORT) / BLOCK;

/// A block of ports that one play holds while its games run: an flock on the
/// block's file in a per-user directory keeps every other play of this user's,
/// whichever process, tree or worktree runs it, off the block, and the kernel lets
/// go of it however the holder ends. Each port was free to bind when claimed, so a
/// block that another user's or another program's socket holds is passed over.
pub struct Ports {
    pub base: u16,
    _lock: std::fs::File,
}

fn ports_dir() -> PathBuf {
    std::env::temp_dir().join(format!("civ3r-ports-{}", unsafe { libc::getuid() }))
}

fn bindable(port: u16) -> bool {
    std::net::UdpSocket::bind(("0.0.0.0", port)).is_ok() && std::net::TcpListener::bind(("0.0.0.0", port)).is_ok()
}

fn parse_port_range(text: &str) -> Option<(u16, u16)> {
    let mut parts = text.split_whitespace();
    let lo: u16 = parts.next()?.parse().ok()?;
    let hi: u16 = parts.next()?.parse().ok()?;
    (lo <= hi).then_some((lo, hi))
}

/// The kernel's ephemeral UDP/TCP port range when exposed (Linux sysctl), so
/// a customized range below PORT_LIMIT is still avoided.
fn ephemeral_port_range() -> Option<(u16, u16)> {
    let text = std::fs::read_to_string("/proc/sys/net/ipv4/ip_local_port_range").ok()?;
    parse_port_range(&text)
}

fn overlaps_range(base: u16, count: u16, range: Option<(u16, u16)>) -> bool {
    let Some((lo, hi)) = range else { return false };
    let last = base.saturating_add(count.saturating_sub(1));
    base <= hi && last >= lo
}

/// Claims a free block, starting the search at a place of its own so that plays
/// started together rarely try the same blocks.
pub fn claim_ports() -> Result<Ports, String> {
    use std::os::unix::fs::DirBuilderExt;
    use std::os::unix::io::AsRawFd;
    let dir = ports_dir();
    std::fs::DirBuilder::new().recursive(true).mode(0o700).create(&dir).map_err(|e| format!("{}: {e}", dir.display()))?;
    let ephemeral = ephemeral_port_range();
    static NEXT: std::sync::atomic::AtomicU16 = std::sync::atomic::AtomicU16::new(0);
    let start = (std::process::id() as u16).wrapping_mul(97).wrapping_add(NEXT.fetch_add(1, std::sync::atomic::Ordering::Relaxed));
    // First pass avoids any overlap with the kernel's ephemeral port range;
    // the second pass falls back only if the host's range covers the whole pool.
    for avoid_ephemeral in [true, false] {
        for k in 0..BLOCKS {
            let n = (start.wrapping_add(k)) % BLOCKS;
            let base = FIRST_PORT + n * BLOCK;
            if avoid_ephemeral && overlaps_range(base, BLOCK, ephemeral) {
                continue;
            }
            let path = dir.join(format!("block-{n}"));
            let file = std::fs::OpenOptions::new().create(true).truncate(false).write(true).open(&path).map_err(|e| format!("{}: {e}", path.display()))?;
            if unsafe { libc::flock(file.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) } != 0 {
                continue;
            }
            if (base..base + BLOCK).all(bindable) {
                return Ok(Ports { base, _lock: file });
            }
        }
    }
    Err(format!("no free block of {BLOCK} ports from {FIRST_PORT} (claims in {})", dir.display()))
}

fn launch(p: &Play, o: &Options, dir: &Path, g: usize, slots: &crate::slots::Slots, ports: &Ports) -> Result<Game, String> {
    let s = p.session;
    let name = letter(g).to_string();
    let overlay = dir.join(&name).join("overlay");
    let conquests = overlay.join("Conquests");
    io(&conquests, std::fs::create_dir_all(&conquests))?;
    for f in ["HighScores.cv3", "CampaignRecord.hof"] {
        let path = conquests.join(f);
        io(&path, std::fs::write(&path, b""))?;
    }
    let folder = conquests.join("Saves");
    for (sg, path) in &s.saves {
        if *sg == g {
            io(&folder, std::fs::create_dir_all(&folder))?;
            let from = o.repo.join(path);
            let name = from.file_name().ok_or("a save without a name")?;
            io(&from, std::fs::copy(&from, folder.join(name)))?;
        }
    }
    let ini = conquests.join("conquests.ini");
    io(&ini, std::fs::write(&ini, b"[Conquests]\r\n"))?;
    let log = dir.join(&name).join("log");
    let file = io(&log, std::fs::File::create(&log))?;
    let mut cmd = Command::new(&p.exes[g]);
    cmd.current_dir(dir)
        .env("CIV3R_DETERMINISTIC", "1")
        .env("CIV3R_CONTROL", sockets(ports).join(format!("ctl-{name}")))
        .env("CIV3R_OVERLAY", &overlay)
        .env("CIV3R_OVERLAY_HIDE", "Conquests/Saves")
        .env("CIV3_DIR", &o.game)
        .env("CIV3R_NET_PORT", ports.base.to_string())
        .env("CIV3R_NET_LAN", dir.join("lan"))
        .env("CIV3R_NET_TIMEOUT_MS", "3000")
        .env("SDL_VIDEO_DRIVER", "offscreen")
        .env("SDL_AUDIO_DRIVER", "dummy")
        .env("CIV3R_HEADLESS", "1")
        .env("DBUS_SESSION_BUS_ADDRESS", "disabled:")
        .env("DBUS_SYSTEM_BUS_ADDRESS", "disabled:")
        .env_remove("CIV3R_SCRIPT")
        .env_remove("CIV3R_PREFIX_PLAN")
        .stdin(Stdio::null())
        .stdout(file.try_clone().map_err(|e| e.to_string())?)
        .stderr(file);
    if !o.memory {
        cmd.env("CIV3R_NO_MEMORY_HASH", "1");
    }
    if let Some(d) = &o.logs.coverage {
        let gcov_dir = d.join(format!("{}-{name}", s.name));
        let _ = std::fs::create_dir_all(&gcov_dir);
        cmd.env("LLVM_PROFILE_FILE", d.join(format!("{}-{name}.profraw", s.name)))
            .env("GCOV_PREFIX", gcov_dir)
            .env("GCOV_PREFIX_STRIP", "0");
    }
    // Two source trees have different build identities. Session-specific
    // overrides still exercise the rejection of a mismatched peer.
    if p.paired {
        cmd.env("CIV3R_NET_BUILD_KEY", "1111111111111111111111111111111111111111");
    }
    for (eg, k, v) in &s.env {
        if *eg == g {
            cmd.env(k, v);
        }
    }
    // Its own process group, so that a run that ends kills what it started.
    cmd.process_group(0);
    slots.inherit(&mut cmd, false);
    let child = cmd.spawn().map_err(|e| format!("{}: {e}", p.exes[g].display()))?;
    Ok(Game { child, lines: None, log, overlay, ended: false })
}

/// Sends `step` to the game and waits for its answer until `deadline`.
fn send(game: &mut Game, sockets: &Path, name: char, step: &str, deadline: Instant) -> Result<(), String> {
    use std::io::Write;
    if game.ended {
        return Err(format!("{name}: {step}: the game has ended"));
    }
    if game.lines.is_none() {
        let path = sockets.join(format!("ctl-{name}"));
        let left = deadline.saturating_duration_since(Instant::now()).as_secs_f64().min(120.0);
        let sock = connect(path.to_str().ok_or("a socket's path is not UTF-8")?, left).map_err(|e| format!("{name}: its control socket: {e}\n{}", tail(&game.log)))?;
        game.lines = Some(Lines { sock, buf: Vec::new() });
    }
    let lines = game.lines.as_mut().unwrap();
    let mut writer = lines.sock.try_clone().map_err(|e| e.to_string())?;
    if writer.write_all(format!("{step}\n").as_bytes()).is_err() {
        return Err(format!("{name}: {step}: the game went away\n{}", tail(&game.log)));
    }
    let left = deadline.saturating_duration_since(Instant::now()).as_secs_f64();
    match lines.read(left.max(0.001)) {
        Read1::Line(answer) if answer.starts_with("ok") => {
            // A quit answers before the game ends.
            if step == "quit" {
                game.ended = true;
            }
            Ok(())
        }
        Read1::Line(answer) => Err(format!("{name}: {step}: {answer}\n{}", tail(&game.log))),
        Read1::Closed if step == "quit" => {
            game.ended = true;
            Ok(())
        }
        Read1::Closed => {
            game.ended = true;
            // A game that its player quit (the game's own Quit) ends well.
            let end = Instant::now() + Duration::from_secs(30);
            while Instant::now() < end {
                match game.child.try_wait() {
                    Ok(Some(status)) if status.success() => return Ok(()),
                    Ok(Some(_)) | Err(_) => break,
                    Ok(None) => std::thread::sleep(Duration::from_millis(20)),
                }
            }
            Err(format!("{name}: {step}: the game ended\n{}", tail(&game.log)))
        }
        Read1::Timeout => Err(format!("{name}: {step}: no answer before the session's limit (CIV3R_SESSION_TIMEOUT)\n{}", tail(&game.log))),
    }
}

/// The hashes in a game's log, as golden's.
fn hashes(log: &str) -> Vec<(&'static str, String)> {
    let mut out = Vec::new();
    for line in log.lines() {
        for kind in ["value", "screen", "state"] {
            let mark = format!("{kind} hash ");
            if let Some(k) = line.find(&mark) {
                let after = &line[k + mark.len()..];
                let end = after.find(|c: char| !c.is_ascii_hexdigit()).unwrap_or(after.len());
                out.push((kind, after[..end].to_owned()));
            }
        }
    }
    out
}

/// What a game left: its hashes, then its saves', then the Hall of Fame's.
fn game_report(s: &Session, o: &Options, g: usize, game: &Game) -> Result<Report, String> {
    let n = format!("{}/{}", s.name, letter(g));
    let log = String::from_utf8_lossy(&io(&game.log, std::fs::read(&game.log))?).into_owned();
    if let Some(fault) = guest_fault(&log) {
        return Err(format!("game fault: {fault}\n{n}: the game failed"));
    }
    let mut r = Report::default();
    let found = hashes(&log);
    for (kind, h) in &found {
        r.lines.push(format!("{n}: {kind} hash {h}"));
    }
    let count = |kind: &str| found.iter().filter(|(k, _)| *k == kind).count();
    if count("value") != s.hashes[g] || count("screen") != s.hashes[g] {
        r.error = Some(format!("game output differs: {n}: expected {} value and screen hashes, found {} and {}",
            s.hashes[g], count("value"), count("screen")));
    }
    let mut saves: Vec<PathBuf> = Vec::new();
    for folder in ["Conquests/Saves/Auto", "Conquests/Saves"] {
        let mut found: Vec<PathBuf> = std::fs::read_dir(game.overlay.join(folder))
            .map(|d| d.flatten().map(|e| e.path()).filter(|p| p.extension().is_some_and(|x| x.eq_ignore_ascii_case("sav"))).collect())
            .unwrap_or_default();
        found.sort();
        // Not the saves it started with.
        found.retain(|p| !s.saves.iter().any(|(sg, path)| *sg == g && Path::new(path).file_name() == p.file_name()));
        if folder == "Conquests/Saves" && found.len() != s.saved[g] && r.error.is_none() {
            r.error = Some(format!("game output differs: {n}: expected {} saves in Saves, found {}", s.saved[g], found.len()));
        }
        saves.extend(found);
    }
    for path in &saves {
        let hash = save::hash(path, true)?;
        let rel = path.strip_prefix(&game.overlay).unwrap_or(path).display().to_string();
        r.lines.push(format!("{n}: save {hash} {rel}"));
    }
    for (sg, text) in &s.says {
        if *sg == g && !log.contains(text.as_str()) && r.error.is_none() {
            r.error = Some(format!("game output differs: {n}: its log does not say \"{text}\""));
        }
    }
    let _ = o;
    Ok(r)
}

/// Plays a session, and gives each game's report.
pub fn play(p: &Play, o: &Options) -> Result<Vec<Report>, String> {
    let s = p.session;
    let ports = claim_ports()?;
    let socks = sockets(&ports);
    // A path over the Unix socket limit makes every game exit before it
    // can answer. All peers have a one-letter suffix, so check one path.
    let control = socks.join("ctl-a");
    SocketAddr::from_pathname(&control).map_err(|e| format!("multiplayer control socket {}: {e}", control.display()))?;
    let dir = o.work.join(format!("{}{}", s.name, if p.tag.is_empty() { String::new() } else { format!("-{}", p.tag) }));
    let _ = std::fs::remove_dir_all(&dir);
    io(&dir, std::fs::create_dir_all(&dir))?;
    // One slot for the whole play: the harness steps one game at a time, so its
    // games together use about 0.6 of a CPU (107 CPU-s over 179 s of the 35
    // sessions' play, on a 24-thread Ryzen 9 9900X), its peers mostly waiting.
    let slots = crate::slots::Slots::acquire(1)?;
    let limit = std::env::var("CIV3R_SESSION_TIMEOUT").ok().and_then(|v| v.parse::<u64>().ok()).unwrap_or(1800);
    let deadline = Instant::now() + if limit == 0 { Duration::from_secs(u64::MAX / 4) } else { Duration::from_secs(limit) };
    io(&socks, std::fs::create_dir_all(&socks))?;
    let mut games = Vec::new();
    for g in 0..s.games {
        match launch(p, o, &dir, g, &slots, &ports) {
            Ok(game) => games.push(game),
            Err(error) => {
                for game in &mut games {
                    unsafe { libc::kill(-(game.child.id() as i32), libc::SIGKILL) };
                    let _ = game.child.wait();
                    remove_instance_lock(&game.overlay);
                }
                let _ = std::fs::remove_dir_all(&socks);
                return Err(error);
            }
        }
    }
    // Every peer holds the reservation until it exits.
    drop(slots);
    let mut result = Ok(());
    for step in steps(&s.script, s.games)? {
        if heavy::draining().is_some() {
            result = Err("drained: `golden stop` was asked".to_owned());
            break;
        }
        match step {
            Step::Game(g, text) => {
                if let Err(e) = send(&mut games[g], &socks, letter(g), &text, deadline) {
                    result = Err(e);
                    break;
                }
            }
            Step::Kill(g) => {
                let _ = games[g].child.kill();
                let _ = games[g].child.wait();
                games[g].ended = true;
                remove_instance_lock(&games[g].overlay);
            }
            Step::Exit(g) => {
                let mut left = 400;
                while !games[g].ended && result.is_ok() {
                    if left == 0 {
                        result = Err(format!("{}: did not end after 120 s of its time", letter(g)));
                        break;
                    }
                    left -= 1;
                    // The others too: a game may wait for the session before it ends.
                    for o in std::iter::once(g).chain((0..games.len()).filter(|o| *o != g)) {
                        if games[o].ended {
                            continue;
                        }
                        if let Err(e) = send(&mut games[o], &socks, letter(o), "wait 300", deadline) {
                            result = Err(e);
                            break;
                        }
                    }
                }
                if result.is_err() {
                    break;
                }
            }
        }
    }
    // The games left quit, the host last, as their players would.
    for g in (0..s.games).rev() {
        if !games[g].ended {
            if let Err(e) = send(&mut games[g], &socks, letter(g), "quit", deadline) {
                result = result.and(Err(e));
            }
        }
    }
    let mut fault = None;
    for (g, game) in games.iter_mut().enumerate() {
        let end = Instant::now() + Duration::from_secs(30);
        loop {
            match game.child.try_wait() {
                Ok(Some(status)) => {
                    if let Some(signal) = status.signal().filter(|&s| fault_signal(s)) {
                        fault.get_or_insert((g, signal));
                    }
                    break;
                }
                Ok(None) if Instant::now() < end => std::thread::sleep(Duration::from_millis(20)),
                _ => {
                    let _ = game.child.kill();
                    let _ = game.child.wait();
                    result = result.and(Err(format!("a game of {} did not end after quit", s.name)));
                    break;
                }
            }
        }
        unsafe { libc::kill(-(game.child.id() as i32), libc::SIGKILL) };
        remove_instance_lock(&game.overlay);
    }
    let _ = std::fs::remove_dir_all(&socks);
    if let Some((g, signal)) = fault {
        return Err(format!("game fault: native signal {signal} in game {}\n{}", letter(g), result.err().unwrap_or_default()));
    }
    if let Err(error) = result {
        for game in &games {
            if let Ok(log) = std::fs::read(&game.log) {
                if let Some(fault) = guest_fault(&String::from_utf8_lossy(&log)) {
                    return Err(format!("game fault: {fault}\n{error}"));
                }
            }
        }
        return Err(error);
    }
    let mut reports = Vec::new();
    for (g, game) in games.iter().enumerate() {
        reports.push(game_report(s, o, g, game)?);
    }
    if o.keep_saves.is_none() {
        let _ = std::fs::remove_dir_all(&dir);
    }
    Ok(reports)
}

/// Plays the plays, `jobs` at a time, each with ports of its own (`claim_ports`).
pub fn play_all(plays: &[Play], o: &Options, jobs: usize) -> Vec<Result<Vec<Report>, String>> {
    let next = Mutex::new(0usize);
    let out: Vec<Mutex<Option<Result<Vec<Report>, String>>>> = plays.iter().map(|_| Mutex::new(None)).collect();
    std::thread::scope(|scope| {
        for _ in 0..jobs.max(1).min(plays.len().max(1)) {
            scope.spawn(|| {
                loop {
                    if heavy::drain_requested() { break; }
                    let k = {
                        let mut n = next.lock().unwrap();
                        let k = *n;
                        *n += 1;
                        k
                    };
                    let Some(p) = plays.get(k) else { break };
                    let r = play(p, o);
                    *out[k].lock().unwrap() = Some(r);
                }
            });
        }
    });
    heavy::stop_if_draining("playing multiplayer sessions");
    out.into_iter().map(|m| m.into_inner().unwrap().unwrap_or_else(|| Err("not played".to_owned()))).collect()
}

/// The variants of `golden mp check`: what each game plays.
pub fn variants(on: &Path, off: &Path, games: usize) -> Vec<(&'static str, Vec<PathBuf>)> {
    vec![
        ("with", vec![on.to_owned(); games]),
        ("without", vec![off.to_owned(); games]),
        ("mixed", (0..games).map(|g| if g == 0 { on.to_owned() } else { off.to_owned() }).collect()),
    ]
}

/// The lines of a session's reports, for comparing: its games' in order.
pub fn lines(reports: &[Report]) -> Vec<String> {
    reports.iter().flat_map(|r| r.lines.iter().cloned()).collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn port_blocks_are_never_shared() {
        let held: Vec<Ports> = (0..8).map(|_| claim_ports().unwrap()).collect();
        let ephemeral = ephemeral_port_range();
        for p in &held {
            assert!(p.base >= FIRST_PORT && p.base + BLOCK <= PORT_LIMIT);
            if !overlaps_range(FIRST_PORT, BLOCKS * BLOCK, ephemeral) {
                assert!(!overlaps_range(p.base, BLOCK, ephemeral));
            }
        }
        let mut bases: Vec<u16> = held.iter().map(|p| p.base).collect();
        bases.sort_unstable();
        bases.dedup();
        assert_eq!(bases.len(), held.len());
        // Another process's claims are a separate open file of the same lock.
        let other = std::process::Command::new("flock").arg("-n").arg(ports_dir().join(format!("block-{}", (held[0].base - FIRST_PORT) / BLOCK))).arg("true").status();
        if let Ok(status) = other {
            assert!(!status.success(), "another process took a held block");
        }
        let base = held[0].base;
        drop(held);
        // A port another socket holds puts its block out of reach.
        let busy = std::net::UdpSocket::bind(("0.0.0.0", base + 3)).ok();
        for _ in 0..4 {
            let p = claim_ports().unwrap();
            assert!(busy.is_none() || p.base != base);
        }
    }

    #[test]
    fn ephemeral_range_overlap() {
        assert_eq!(parse_port_range("32768\t60999\n"), Some((32768, 60999)));
        assert_eq!(parse_port_range("bad"), None);
        assert!(!overlaps_range(32736, 32, Some((32768, 60999))));
        assert!(overlaps_range(32737, 32, Some((32768, 60999))));
        assert!(overlaps_range(32768, 32, Some((32768, 60999))));
        assert!(!overlaps_range(20000, 32, None));
    }

    #[test]
    fn steps_go_to_the_games_named() {
        let s = steps("a: wait idle; click 1 2; ab: wait 500; kill b; c:; b: quit", 3).unwrap();
        assert_eq!(
            s,
            vec![
                Step::Game(0, "wait idle".into()),
                Step::Game(0, "click 1 2".into()),
                Step::Game(0, "wait 500".into()),
                Step::Game(1, "wait 500".into()),
                Step::Kill(1),
                Step::Game(1, "quit".into()),
            ]
        );
        assert!(steps("d: wait 1", 3).is_err());
        // A step's own colon is no game's.
        assert_eq!(steps("a: dialog C:/x", 2).unwrap(), vec![Step::Game(0, "dialog C:/x".into())]);
    }

    #[test]
    fn sessions_parse() {
        let s = parse(
            "lobby = wait idle\n\
             session lan games=2 hashes=a:1 b:1 saved=a:1 env=b:CIV3R_NET_BUILD_KEY=x says=b:another build | a:turned away script=ab: $lobby; a: hash\n",
        )
        .unwrap();
        assert_eq!(s[0].games, 2);
        assert_eq!(s[0].hashes, vec![1, 1]);
        assert_eq!(s[0].saved, vec![1, 0]);
        assert_eq!(s[0].env, vec![(1, "CIV3R_NET_BUILD_KEY".into(), "x".into())]);
        assert_eq!(s[0].says, vec![(1, "another build".into()), (0, "turned away".into())]);
        assert_eq!(steps(&s[0].script, 2).unwrap().len(), 3);
    }
}
