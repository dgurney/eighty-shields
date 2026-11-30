//! The machine's lock for heavy work (and tools/tests/heavy.sh's): one run at a time holds it
//! at the lowest priority; another waits for it. It is an flock, which the
//! kernel lets go of when the last process holding it ends, however it ends.
//!
//! Beside it, the register (`Entry`) has a file per process that holds the lock or
//! waits for it (`golden lock --status`).
//!
//! While a process holds it, a watchdog thread ends the run when the machine runs
//! short of memory or a filesystem the run writes to runs short of space, before
//! the machine freezes or fills (`Limits`). A drain marker beside the lock
//! (`golden stop`) stops new runs and the current one at its next step.

use std::ffi::CString;
use std::os::unix::ffi::OsStrExt;
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::sync::atomic::{AtomicBool, AtomicI32, Ordering};
use std::time::{Duration, Instant};

/// The exit status of a run that a drain stopped or refused (`golden stop`).
pub const DRAINED: i32 = 75;
/// The exit status of a run that the watchdog ended, or that the disk floor refused.
pub const ENDED: i32 = 74;

/// Where the lock, its register and the drain marker are: /tmp, which a reboot
/// clears, or CIV3R_HEAVY_DIR, which only tools/tests/heavy_test.sh sets.
fn base() -> PathBuf {
    std::env::var_os("CIV3R_HEAVY_DIR").map_or_else(|| PathBuf::from("/tmp"), PathBuf::from)
}

fn named(suffix: &str) -> PathBuf {
    base().join(format!("civ3r-heavy-{}{suffix}", unsafe { libc::getuid() }))
}

fn lock_path() -> PathBuf {
    named(".lock")
}

fn register_dir() -> PathBuf {
    named(".d")
}

fn drain_path() -> PathBuf {
    named(".drain")
}

pub fn drain_requested() -> bool {
    drain_path().exists()
}

fn c_path(p: &Path) -> CString {
    CString::new(p.as_os_str().as_bytes()).unwrap()
}

/// What names the agent session a process runs for: Claude Code and Codex give it
/// to every command they run.
const SESSION_VARS: [&str; 2] = ["CLAUDE_CODE_SESSION_ID", "CODEX_THREAD_ID"];

fn sessions() -> Vec<String> {
    SESSION_VARS.iter().filter_map(|v| std::env::var(v).ok()).filter(|s| !s.is_empty()).collect()
}

fn now() -> i64 {
    unsafe { libc::time(std::ptr::null_mut()) }
}

/// When a process started, as the system gives it (Linux: field 22 of
/// /proc/<pid>/stat), so that a pid used again by another process since isn't
/// taken for it.
fn started(pid: i32) -> Option<String> {
    if cfg!(target_os = "linux") {
        let stat = std::fs::read_to_string(format!("/proc/{pid}/stat")).ok()?;
        stat.rsplit_once(')')?.1.split_whitespace().nth(19).map(str::to_owned)
    } else {
        let out = std::process::Command::new("ps").args(["-o", "lstart=", "-p", &pid.to_string()]).output().ok()?;
        let text = String::from_utf8_lossy(&out.stdout).trim().to_owned();
        (!text.is_empty()).then_some(text)
    }
}

/// A process that holds the lock or waits for it: the file `<pid>` in the register,
/// of `key value` lines. The process removes it when it lets go; one that ends
/// without letting go (killed, or `golden lock` under a holder, which becomes its
/// command) leaves it, and whoever reads the register next removes it.
#[derive(Debug, PartialEq)]
pub struct Entry {
    pub pid: i32,
    /// `started(pid)` when it was written.
    pub start: String,
    pub holding: bool,
    pub what: String,
    pub cwd: String,
    /// Seconds since the epoch at which it began to wait or took the lock.
    pub since: i64,
    pub sessions: Vec<String>,
}

impl Entry {
    fn mine(what: &str, holding: bool) -> Entry {
        let pid = unsafe { libc::getpid() };
        Entry {
            pid,
            start: started(pid).unwrap_or_default(),
            holding,
            what: what.replace('\n', " "),
            cwd: std::env::current_dir().map(|d| d.display().to_string()).unwrap_or_default(),
            since: now(),
            sessions: sessions(),
        }
    }

    fn text(&self) -> String {
        let mut text = format!("state {}\nstart {}\nwhat {}\ncwd {}\nsince {}\n", if self.holding { "holding" } else { "waiting" }, self.start, self.what, self.cwd, self.since);
        for s in &self.sessions {
            text += &format!("session {s}\n");
        }
        text
    }

    fn parse(pid: i32, text: &str) -> Entry {
        let mut e = Entry { pid, start: String::new(), holding: false, what: String::new(), cwd: String::new(), since: 0, sessions: Vec::new() };
        for line in text.lines() {
            let (key, value) = line.split_once(' ').unwrap_or((line, ""));
            match key {
                "state" => e.holding = value == "holding",
                "start" => e.start = value.to_owned(),
                "what" => e.what = value.to_owned(),
                "cwd" => e.cwd = value.to_owned(),
                "since" => e.since = value.parse().unwrap_or(0),
                "session" => e.sessions.push(value.to_owned()),
                _ => {}
            }
        }
        e
    }

    /// One line for `golden lock --status`.
    pub fn line(&self) -> String {
        let mut line = format!("{} pid {} since {}: {} (in {})", if self.holding { "holding" } else { "waiting" }, self.pid, hhmm(self.since), self.what, self.cwd);
        for s in &self.sessions {
            line += &format!(" [session {s}]");
        }
        line
    }
}

/// Written whole under another name and renamed, so that a reader never sees half of it.
fn write_whole(path: &Path, text: &str) -> std::io::Result<()> {
    let tmp = path.with_extension(format!("{}.tmp", unsafe { libc::getpid() }));
    std::fs::write(&tmp, text)?;
    std::fs::rename(&tmp, path)
}

fn register(dir: &Path, e: &Entry) {
    use std::os::unix::fs::DirBuilderExt;
    std::fs::DirBuilder::new().recursive(true).mode(0o700).create(dir).expect("cannot make the heavy lock's register");
    write_whole(&dir.join(e.pid.to_string()), &e.text()).expect("cannot write to the heavy lock's register");
}

fn forget_me() {
    let _ = std::fs::remove_file(register_dir().join(unsafe { libc::getpid() }.to_string()));
}

fn alive(pid: i32) -> bool {
    unsafe { libc::kill(pid, 0) == 0 || std::io::Error::last_os_error().raw_os_error() == Some(libc::EPERM) }
}

/// The live entries in `dir`, the holder first; it removes those of processes that
/// ended, and those whose pid another process has now.
fn entries_in(dir: &Path) -> Vec<Entry> {
    let mut all = Vec::new();
    for file in std::fs::read_dir(dir).into_iter().flatten().flatten() {
        let name = file.file_name().to_string_lossy().into_owned();
        let Ok(pid) = name.split('.').next().unwrap_or("").parse::<i32>() else { continue };
        if !alive(pid) {
            let _ = std::fs::remove_file(file.path());
        } else if !name.contains('.') {
            let Ok(text) = std::fs::read_to_string(file.path()) else { continue };
            let e = Entry::parse(pid, &text);
            if started(pid).is_some_and(|s| s != e.start) {
                let _ = std::fs::remove_file(file.path());
            } else {
                all.push(e);
            }
        }
    }
    all.sort_by_key(|e| (!e.holding, e.since, e.pid));
    all
}

/// The processes that hold the lock or wait for it.
pub fn entries() -> Vec<Entry> {
    entries_in(&register_dir())
}

const ENV: &str = "CIV3R_HEAVY";
const ENV_OWNER: &str = "CIV3R_HEAVY_OWNER";

/// A process as `end_run` and the watchdog see it.
#[derive(Clone, Debug, PartialEq)]
struct Proc {
    pid: i32,
    ppid: i32,
    /// The CIV3R_HEAVY_OWNER of its environment (Linux only, and only where it may be read).
    owner: Option<i32>,
    rss_kib: u64,
    name: String,
}

/// The machine's processes but zombies: on Linux from /proc, elsewhere from ps,
/// which gives no other process's environment.
fn processes() -> Vec<Proc> {
    let mut all = Vec::new();
    if cfg!(target_os = "linux") {
        let page_kib = (unsafe { libc::sysconf(libc::_SC_PAGESIZE) } as u64 / 1024).max(1);
        for dir in std::fs::read_dir("/proc").into_iter().flatten().flatten() {
            let Ok(pid) = dir.file_name().to_string_lossy().parse::<i32>() else { continue };
            let Ok(stat) = std::fs::read_to_string(format!("/proc/{pid}/stat")) else { continue };
            let Some((head, rest)) = stat.rsplit_once(')') else { continue };
            let mut fields = rest.split_whitespace();
            let (Some(state), Some(ppid)) = (fields.next(), fields.next().and_then(|p| p.parse().ok())) else { continue };
            if state == "Z" {
                continue;
            }
            let rss_kib = std::fs::read_to_string(format!("/proc/{pid}/statm")).ok().and_then(|t| t.split_whitespace().nth(1)?.parse::<u64>().ok()).unwrap_or(0) * page_kib;
            let owner = std::fs::read(format!("/proc/{pid}/environ")).ok().and_then(|env| {
                env.split(|b| *b == 0).find_map(|v| v.strip_prefix(format!("{ENV_OWNER}=").as_bytes()).and_then(|o| std::str::from_utf8(o).ok()?.parse().ok()))
            });
            let name = head.split_once('(').map_or("", |(_, n)| n).to_owned();
            all.push(Proc { pid, ppid, owner, rss_kib, name });
        }
    } else if let Ok(out) = std::process::Command::new("ps").args(["-axo", "pid=,ppid=,stat=,rss=,comm="]).output() {
        for line in String::from_utf8_lossy(&out.stdout).lines() {
            let f: Vec<&str> = line.split_whitespace().collect();
            let [pid, ppid, state, rss, name @ ..] = f.as_slice() else { continue };
            let (Ok(pid), Ok(ppid)) = (pid.parse(), ppid.parse()) else { continue };
            if !state.starts_with('Z') {
                all.push(Proc { pid, ppid, owner: None, rss_kib: rss.parse().unwrap_or(0), name: name.join(" ") });
            }
        }
    }
    all
}

/// `pid` and its ancestors.
fn lineage(all: &[Proc], pid: i32) -> Vec<i32> {
    let mut chain = vec![pid];
    let mut p = pid;
    while let Some(parent) = all.iter().find(|q| q.pid == p).map(|q| q.ppid).filter(|pp| *pp > 1 && !chain.contains(pp)) {
        chain.push(parent);
        p = parent;
    }
    chain
}

/// The processes of the runs that `holders` hold or wait for the lock for: their
/// descendants and those whose environment names one of `owners` (CIV3R_HEAVY_OWNER,
/// which a process keeps when it leaves the holder's tree, by setsid or because its
/// parent ended), and the descendants of those; never one of `spared`.
fn run_of(all: &[Proc], holders: &[i32], owners: &[i32], spared: &[i32]) -> Vec<i32> {
    let mut run: Vec<i32> = all.iter().filter(|p| p.owner.is_some_and(|o| owners.contains(&o))).map(|p| p.pid).collect();
    let mut grew = true;
    while grew {
        grew = false;
        for p in all {
            if !run.contains(&p.pid) && !holders.contains(&p.pid) && (holders.contains(&p.ppid) || run.contains(&p.ppid)) {
                run.push(p.pid);
                grew = true;
            }
        }
    }
    run.retain(|p| !spared.contains(p) && !holders.contains(p));
    run
}

/// How long a run's processes have after SIGTERM before SIGKILL: enough for scripts'
/// traps, among them tools/tests/container.sh's removal of its container.
const GRACE: Duration = Duration::from_secs(5);

/// Ends the runs of `holders` (`run_of`, with the processes whose environment
/// names one of `owners`), and the holders with them when `with_holders`:
/// SIGTERM to each process, then SIGKILL to what is left after `GRACE`. Each
/// process is signalled by itself, never by its process group or session, which
/// an agent's shell may share with the agent.
fn end_runs(holders: &[i32], owners: &[i32], with_holders: bool) {
    let me = unsafe { libc::getpid() };
    let targets = || {
        let all = processes();
        let spared = lineage(&all, me);
        let mut t = run_of(&all, holders, owners, &spared);
        if with_holders {
            t.extend(holders.iter().filter(|h| !spared.contains(h) && all.iter().any(|p| p.pid == **h)));
        }
        t
    };
    for p in targets() {
        unsafe { libc::kill(p, libc::SIGTERM) };
    }
    let deadline = Instant::now() + GRACE;
    loop {
        let left = targets();
        if left.is_empty() {
            return;
        }
        if Instant::now() >= deadline {
            for p in left {
                unsafe { libc::kill(p, libc::SIGKILL) };
            }
            return;
        }
        std::thread::sleep(Duration::from_millis(100));
    }
}

/// Ends the processes and everything they started, as `golden stop --now` ends
/// a run: for `golden gate`, whose jobs stop once one of them fails. What the
/// jobs started names this process, the lock's holder, as its owner, and leaves
/// their tree where its parent ends first (ctest's tests, a verify's games):
/// those are ended too, or one that outlives the gate keeps the lock's
/// descriptor, and the next heavy run waits for it.
pub fn end_processes(pids: &[i32]) {
    if !pids.is_empty() {
        let mut owners = pids.to_vec();
        owners.push(unsafe { libc::getpid() });
        end_runs(pids, &owners, true);
    }
}

#[cfg(not(target_os = "macos"))]
fn parent_of(pid: i32) -> i32 {
    let Ok(stat) = std::fs::read_to_string(format!("/proc/{pid}/stat")) else { return 0 };
    stat.rsplit_once(')').and_then(|(_, rest)| rest.split_whitespace().nth(1)?.parse().ok()).unwrap_or(0)
}

/// macOS has no /proc, and its ninja starts commands with every descriptor
/// closed (POSIX_SPAWN_CLOEXEC_DEFAULT), the lock's too: without the walk up
/// to CIV3R_HEAVY_OWNER, a build's own step that takes the lock (the release
/// build's PGO training, tools/pgo-train.sh) would wait for the build.
#[cfg(target_os = "macos")]
fn parent_of(pid: i32) -> i32 {
    unsafe {
        let mut info: libc::proc_bsdinfo = std::mem::zeroed();
        let size = std::mem::size_of::<libc::proc_bsdinfo>() as libc::c_int;
        if libc::proc_pidinfo(pid, libc::PROC_PIDTBSDINFO, 0, (&raw mut info).cast(), size) != size {
            return 0;
        }
        info.pbi_ppid as i32
    }
}

/// Whether the process CIV3R_HEAVY_OWNER names is an ancestor of this one and the
/// lock's file names it as the holder.
fn ancestor_holds() -> bool {
    let Ok(owner) = std::env::var(ENV_OWNER) else { return false };
    let Ok(owner_pid) = owner.parse::<i32>() else { return false };
    let Ok(text) = std::fs::read_to_string(lock_path()) else { return false };
    if !text.contains(&format!("(pid {owner},")) {
        return false;
    }
    let mut pid = unsafe { libc::getppid() };
    while pid > 1 {
        if pid == owner_pid {
            return true;
        }
        pid = parent_of(pid);
    }
    false
}

/// Whether this process has the lock from its parent: CIV3R_HEAVY names an open
/// descriptor of the lock's file. A name alone is not the lock.
fn held() -> bool {
    let Ok(fd) = std::env::var(ENV) else { return false };
    let Ok(fd) = fd.parse::<i32>() else { return false };
    let path = c_path(&lock_path());
    unsafe {
        let (mut a, mut b): (libc::stat, libc::stat) = (std::mem::zeroed(), std::mem::zeroed());
        if libc::fstat(fd, &mut a) != 0 || libc::stat(path.as_ptr(), &mut b) != 0 {
            return ancestor_holds();
        }
        (a.st_dev == b.st_dev && a.st_ino == b.st_ino) || ancestor_holds()
    }
}

fn hhmm(t: i64) -> String {
    unsafe {
        let t = t as libc::time_t;
        let mut tm: libc::tm = std::mem::zeroed();
        libc::localtime_r(&t, &mut tm);
        format!("{:02}:{:02}", tm.tm_hour, tm.tm_min)
    }
}

fn gib(kib: u64) -> String {
    if kib < 1024 * 1024 { format!("{} MiB", kib / 1024) } else { format!("{:.1} GiB", kib as f64 / (1024.0 * 1024.0)) }
}

// The limits.

/// What the watchdog and the disk check hold a run to; 0 turns one off.
#[derive(Clone, Copy, Debug, PartialEq)]
struct Limits {
    memory_floor_kib: u64,
    /// Percent.
    pressure: f64,
    disk_floor_kib: u64,
}

/// How many samples in a row, a second apart, must be past a memory limit.
const TRIPS: usize = 3;

fn setting(name: &str) -> Option<f64> {
    let v = std::env::var(name).ok().filter(|v| !v.is_empty())?;
    Some(v.parse().unwrap_or_else(|_| panic!("{name} is a number")))
}

/// The limits for a machine with `total_kib` of memory, unless CIV3R_MEM_FLOOR_MB,
/// CIV3R_MEM_PRESSURE or CIV3R_DISK_FLOOR_MB say otherwise.
///
/// The memory floor is a twentieth of the memory, at least 1 GiB. Freezes and
/// out-of-memory kills happened on a machine of 62 GB and 7 GB of swap when a
/// run's processes (once a 55.8 GB tester) took the memory and then the swap; it
/// idles with about 50 GB available. A twentieth, 3.1 GB there, ends such a run
/// while the desktop still has room, and the minimum keeps a small machine's floor
/// useful without ending its run at the start: an 8 GiB Boat sandbox's is 1 GiB.
///
/// The pressure ceiling is 40 for the `full` line's avg10: the share of the last ten
/// seconds in which every task that could run waited for memory. Work that fits
/// keeps it near 0; tens of percent, held for `TRIPS` seconds, is a machine that
/// thrashes towards a freeze.
///
/// The disk floor is 4 GiB: more than a full `civ3-tester all` writes at its peak
/// (about 3 GB: the tester's build directory 1 to 1.6 GB, the game's build without
/// debug information, the golden master's saves), so that a full disk (once 300 MB
/// left) fails the run that fills it while the machine still has room for the rest.
fn limits(total_kib: Option<u64>) -> Limits {
    let mib = |name: &str, default: u64| setting(name).map_or(default, |v| (v * 1024.0) as u64);
    let default_floor = total_kib.map_or(0, |t| (t / 20).max(1024 * 1024));
    Limits {
        memory_floor_kib: mib("CIV3R_MEM_FLOOR_MB", default_floor),
        pressure: setting("CIV3R_MEM_PRESSURE").unwrap_or(40.0),
        disk_floor_kib: mib("CIV3R_DISK_FLOOR_MB", 4 * 1024 * 1024),
    }
}

/// MemTotal and MemAvailable of /proc/meminfo, in KiB.
fn parse_meminfo(text: &str) -> Option<(u64, u64)> {
    let field = |name: &str| text.lines().find_map(|l| l.strip_prefix(name)?.trim().strip_suffix("kB")?.trim().parse().ok());
    Some((field("MemTotal:")?, field("MemAvailable:")?))
}

/// The `full` line's avg10 of /proc/pressure/memory.
fn parse_pressure(text: &str) -> Option<f64> {
    let line = text.lines().find(|l| l.starts_with("full "))?;
    line.split_whitespace().find_map(|f| f.strip_prefix("avg10=")?.parse().ok())
}

#[derive(Clone, Copy, Debug, Default)]
struct Sample {
    available_kib: Option<u64>,
    pressure: Option<f64>,
}

/// Why the run must end, from the latest samples (oldest first): a limit that each
/// of the last `TRIPS` is past.
fn verdict(l: &Limits, samples: &[Sample]) -> Option<String> {
    let last = samples.get(samples.len().checked_sub(TRIPS)?..)?;
    if l.memory_floor_kib > 0 && last.iter().all(|s| s.available_kib.is_some_and(|a| a < l.memory_floor_kib)) {
        let seen: Vec<String> = last.iter().map(|s| gib(s.available_kib.unwrap())).collect();
        return Some(format!("available memory (MemAvailable) stayed under the floor of {} (CIV3R_MEM_FLOOR_MB) for {TRIPS} s: {}", gib(l.memory_floor_kib), seen.join(", ")));
    }
    if l.pressure > 0.0 && last.iter().all(|s| s.pressure.is_some_and(|p| p > l.pressure)) {
        let seen: Vec<String> = last.iter().map(|s| format!("{:.1}", s.pressure.unwrap())).collect();
        return Some(format!("memory pressure (full avg10) stayed over {} % (CIV3R_MEM_PRESSURE) for {TRIPS} s: {} %", l.pressure, seen.join(", ")));
    }
    None
}

/// The space a non-root process may still use on `path`'s filesystem, or on its
/// nearest existing ancestor's (where the run would make it).
fn free_kib(path: &Path) -> Option<u64> {
    let at = path.ancestors().find(|p| p.exists())?;
    let c = c_path(at);
    unsafe {
        let mut s: libc::statvfs = std::mem::zeroed();
        (libc::statvfs(c.as_ptr(), &mut s) == 0).then(|| s.f_bavail as u64 * s.f_frsize as u64 / 1024)
    }
}

/// The first of the paths whose filesystem has less free space than the floor.
fn short_of(floor_kib: u64, free: &[(PathBuf, Option<u64>)]) -> Option<(PathBuf, u64)> {
    if floor_kib == 0 {
        return None;
    }
    free.iter().find_map(|(p, f)| f.filter(|f| *f < floor_kib).map(|f| (p.clone(), f)))
}

/// The filesystems a run writes to: the temporary directory, the user's cache (the
/// tester's default build directory is there), the repository's, the current
/// directory's, the golden master's overlays (CIV3R_GOLDEN_WORK), and what the caller
/// names.
fn written(extra: &[&Path]) -> Vec<PathBuf> {
    let home = std::env::var_os("HOME").map(PathBuf::from);
    let cache = std::env::var_os("XDG_CACHE_HOME").map(PathBuf::from).or_else(|| home.map(|h| h.join(".cache")));
    let mut paths = vec![std::env::temp_dir()];
    paths.extend(cache);
    paths.push(crate::repo_root());
    paths.extend(std::env::current_dir().ok());
    paths.extend(std::env::var_os("CIV3R_GOLDEN_WORK").map(PathBuf::from));
    paths.extend(extra.iter().map(|p| std::path::absolute(p).unwrap_or_else(|_| p.to_path_buf())));
    paths
}

fn disk_shortfall(paths: &[PathBuf], floor_kib: u64) -> Option<String> {
    let free: Vec<_> = paths.iter().map(|p| (p.clone(), free_kib(p))).collect();
    short_of(floor_kib, &free).map(|(p, f)| format!("{} has {} free, under the floor of {} (CIV3R_DISK_FLOOR_MB)", p.display(), gib(f), gib(floor_kib)))
}

// The watchdog.

struct Watch {
    what: String,
    paths: Vec<PathBuf>,
    limits: Limits,
}

static WATCH: Mutex<Option<Watch>> = Mutex::new(None);
/// Directories of this process's to remove if the watchdog or a drain ends it.
static CLEANUP: Mutex<Vec<PathBuf>> = Mutex::new(Vec::new());
/// Held while the watchdog ends the run, so that a thread that exits meanwhile waits
/// for it (`at_exit`).
static ENDING: Mutex<()> = Mutex::new(());
static ENDED_RUN: AtomicBool = AtomicBool::new(false);
static WATCHING: std::sync::Once = std::sync::Once::new();

fn lock<T>(m: &Mutex<T>) -> std::sync::MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

/// The run's exit status is the watchdog's, whichever thread exits first.
extern "C" fn at_exit() {
    if ENDED_RUN.load(Ordering::SeqCst) {
        let _wait = lock(&ENDING);
        unsafe { libc::_exit(ENDED) };
    }
}

/// A directory of this process's to remove if the watchdog or a drain ends the run
/// early, since neither runs the run's own clean-up.
pub fn remove_if_ended(dir: &Path) {
    lock(&CLEANUP).push(dir.to_owned());
}

fn clean_up() {
    for d in std::mem::take(&mut *lock(&CLEANUP)) {
        let _ = std::fs::remove_dir_all(d);
    }
}

/// Ends the run for `why` with one message, then the process.
fn end(what: &str, why: &str) -> ! {
    let _ending = lock(&ENDING);
    ENDED_RUN.store(true, Ordering::SeqCst);
    let me = unsafe { libc::getpid() };
    let all = processes();
    let mut run = run_of(&all, &[me], &[me], &[]);
    run.push(me);
    let (mine, others): (Vec<&Proc>, Vec<&Proc>) = all.iter().partition(|p| run.contains(&p.pid));
    let mut others = others;
    others.sort_by_key(|p| std::cmp::Reverse(p.rss_kib));
    let largest: Vec<String> = others.iter().take(5).map(|p| format!("{} (pid {}) {}", p.name, p.pid, gib(p.rss_kib))).collect();
    eprintln!(
        "the heavy lock's watchdog ended the run {what}: {why}\n  the run's resident memory: {} in {} processes\n  the largest others: {}",
        gib(mine.iter().map(|p| p.rss_kib).sum()),
        mine.len(),
        largest.join(", ")
    );
    end_runs(&[me], &[me], false);
    clean_up();
    forget_me();
    use std::io::Write;
    let _ = std::io::stdout().flush();
    unsafe { libc::_exit(ENDED) }
}

/// Once a second, while this process holds the lock: memory (Linux only: /proc) and
/// the free space of the run's filesystems.
fn watchdog() {
    let mut samples: Vec<Sample> = Vec::new();
    let (mut memory_said, mut pressure_said) = (false, false);
    loop {
        std::thread::sleep(Duration::from_secs(1));
        let (what, paths, limits) = match lock(&WATCH).as_ref() {
            Some(w) => (w.what.clone(), w.paths.clone(), w.limits),
            None => {
                samples.clear();
                continue;
            }
        };
        if cfg!(target_os = "linux") {
            let mut s = Sample::default();
            match std::fs::read_to_string("/proc/meminfo").map(|t| parse_meminfo(&t)) {
                Ok(Some((_, available))) => s.available_kib = Some(available),
                other if !memory_said => {
                    memory_said = true;
                    eprintln!("the heavy lock's watchdog cannot read MemAvailable in /proc/meminfo ({other:?}): it goes on without it");
                }
                _ => {}
            }
            match std::fs::read_to_string("/proc/pressure/memory").map(|t| parse_pressure(&t)) {
                Ok(Some(p)) => s.pressure = Some(p),
                other if !pressure_said && limits.pressure > 0.0 => {
                    pressure_said = true;
                    eprintln!("the heavy lock's watchdog cannot read memory pressure in /proc/pressure/memory ({other:?}): it goes on without it");
                }
                _ => {}
            }
            samples.push(s);
            if samples.len() > TRIPS {
                samples.remove(0);
            }
            if let Some(why) = verdict(&limits, &samples) {
                end(&what, &why);
            }
        }
        if let Some(why) = disk_shortfall(&paths, limits.disk_floor_kib) {
            end(&what, &why);
        }
    }
}

fn watch(what: &str, paths: Vec<PathBuf>, limits: Limits) {
    *lock(&WATCH) = Some(Watch { what: what.to_owned(), paths, limits });
    WATCHING.call_once(|| {
        unsafe { libc::atexit(at_exit) };
        std::thread::Builder::new().name("heavy watchdog".into()).spawn(watchdog).expect("cannot start the heavy lock's watchdog");
    });
}

// The drain.

/// Who asked for the drain and when, from the marker's lines.
fn describe_drain(text: &str) -> String {
    let e = Entry::parse(0, text);
    let by = text.lines().find_map(|l| l.strip_prefix("pid ")).unwrap_or("?");
    let mut who = format!("pid {by} at {} in {}", hhmm(e.since), e.cwd);
    for s in &e.sessions {
        who += &format!(" [session {s}]");
    }
    who
}

fn drain_in(path: &Path) -> Option<String> {
    std::fs::read_to_string(path).ok().map(|t| describe_drain(&t))
}

/// Who asked the heavy runs to drain, while they are to.
pub fn draining() -> Option<String> {
    drain_in(&drain_path())
}

fn drain_message(who: Option<&str>) -> String {
    format!(
        "the heavy runs are draining: `golden stop` was asked by {} (marker {}); `golden resume` (tools/tests/tool.sh golden resume) lets them start again",
        who.unwrap_or("someone, since resumed"),
        drain_path().display()
    )
}

/// Ends this process as a run that a drain stopped, saying what it had done.
pub fn exit_drained(done: &str) -> ! {
    eprintln!("drained after {done}: {}", drain_message(draining().as_deref()));
    clean_up();
    forget_me();
    use std::io::Write;
    let _ = std::io::stdout().flush();
    std::process::exit(DRAINED)
}

/// Between a run's steps: stops it there while the runs drain.
pub fn stop_if_draining(done: &str) {
    if draining().is_some() {
        exit_drained(done);
    }
}

fn mark_drain(path: &Path) -> std::io::Result<()> {
    let mut text = format!("pid {}\nsince {}\ncwd {}\n", unsafe { libc::getpid() }, now(), std::env::current_dir().map(|d| d.display().to_string()).unwrap_or_default());
    for s in sessions() {
        text += &format!("session {s}\n");
    }
    write_whole(path, &text)
}

/// `golden stop [--now]`: the marker, and with `now` the end of the runs that hold
/// the lock or wait for it.
pub fn stop(now: bool) -> i32 {
    if let Err(e) = mark_drain(&drain_path()) {
        eprintln!("{}: {e}", drain_path().display());
        return 2;
    }
    let all = entries();
    println!("{}", drain_message(draining().as_deref()));
    if now {
        let pids: Vec<i32> = all.iter().map(|e| e.pid).collect();
        end_runs(&pids, &pids, true);
        for e in &all {
            println!("ended: {}", e.line());
        }
    } else if let Some(h) = all.iter().find(|e| e.holding) {
        println!("the holder stops at its next step: {}", h.line());
    }
    0
}

/// `golden resume`.
pub fn resume() -> i32 {
    match std::fs::remove_file(drain_path()) {
        Ok(()) => println!("heavy runs may start again"),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => println!("the heavy runs were not draining"),
        Err(e) => {
            eprintln!("{}: {e}", drain_path().display());
            return 2;
        }
    }
    0
}

// Taking the lock.

fn refuse_if_draining() {
    if let Some(who) = draining() {
        eprintln!("refused: {}", drain_message(Some(&who)));
        forget_me();
        std::process::exit(DRAINED);
    }
}

fn refuse_if_short(paths: &[PathBuf], l: &Limits) {
    if let Some(why) = disk_shortfall(paths, l.disk_floor_kib) {
        eprintln!("refused to start a heavy run: {why}");
        forget_me();
        std::process::exit(ENDED);
    }
}

/// The lock, held until `release`; -1 where this process had it already. `writes`
/// are the directories the run writes to beyond those of every run (`written`). It
/// exits with `DRAINED` while the runs drain and with `ENDED` while one of the
/// filesystems is under the disk floor, also when the lock was held already, so
/// that a run's next command stops it there.
pub fn acquire(what: &str, writes: &[&Path]) -> i32 {
    let total = std::fs::read_to_string("/proc/meminfo").ok().and_then(|t| parse_meminfo(&t)).map(|(t, _)| t);
    let limits = limits(total);
    let paths = written(writes);
    refuse_if_draining();
    refuse_if_short(&paths, &limits);
    if held() {
        return -1;
    }
    let path = c_path(&lock_path());
    unsafe {
        let fd = libc::open(path.as_ptr(), libc::O_RDWR | libc::O_CREAT, 0o600);
        assert!(fd >= 0, "cannot open the heavy lock");
        if libc::flock(fd, libc::LOCK_EX | libc::LOCK_NB) != 0 {
            register(&register_dir(), &Entry::mine(what, false));
            let mut holder = [0u8; 4096];
            let n = libc::pread(fd, holder.as_mut_ptr().cast(), holder.len(), 0).max(0) as usize;
            let holder = String::from_utf8_lossy(&holder[..n]);
            let holder = holder.trim();
            eprintln!("waiting for the machine's heavy run to end: {}", if holder.is_empty() { "unknown" } else { holder });
            assert!(libc::flock(fd, libc::LOCK_EX) == 0, "cannot take the heavy lock");
            // What changed while it waited.
            refuse_if_draining();
            refuse_if_short(&paths, &limits);
        }
        let me = Entry::mine(what, true);
        register(&register_dir(), &me);
        libc::ftruncate(fd, 0);
        let text = format!("{what} (pid {}, since {})\n", me.pid, hhmm(me.since));
        libc::pwrite(fd, text.as_ptr().cast(), text.len(), 0);
        // Children inherit it (the descriptor is not close-on-exec).
        let flags = libc::fcntl(fd, libc::F_GETFD);
        libc::fcntl(fd, libc::F_SETFD, flags & !libc::FD_CLOEXEC);
        std::env::set_var(ENV, fd.to_string());
        std::env::set_var(ENV_OWNER, libc::getpid().to_string());
        // Before the lower priority: on Linux it is the calling thread's, so the
        // watchdog keeps the normal one and still runs on a machine that thrashes.
        watch(what, paths, limits);
        // Absolute, unlike nice(), whose -1 result needs errno (named differently on each libc) to tell from a nice of -1.
        libc::setpriority(libc::PRIO_PROCESS as _, 0, 19);
        fd
    }
}

/// Lets go of what `acquire` took.
pub fn release(fd: i32) {
    if fd >= 0 {
        *lock(&WATCH) = None;
        unsafe {
            std::env::remove_var(ENV);
            std::env::remove_var(ENV_OWNER);
            forget_me();
            libc::close(fd);
        }
    }
}

static CHILD: AtomicI32 = AtomicI32::new(0);

extern "C" fn forward(sig: libc::c_int) {
    let child = CHILD.load(Ordering::SeqCst);
    if child > 0 {
        unsafe { libc::kill(child, sig) };
    }
}

/// Runs `cmd` as this process's child while it holds the lock (`fd`), so that the
/// watchdog watches it, and gives the child the signals that end it. Returns its
/// exit status, or 128 and the signal that ended it, as a shell does.
pub fn hold_while(fd: i32, cmd: &mut std::process::Command) -> i32 {
    let child = match cmd.env("CIV3R_HEAVY_PID", std::process::id().to_string()).spawn() {
        Ok(c) => c,
        Err(e) => {
            eprintln!("{:?}: {e}", cmd.get_program());
            release(fd);
            return 127;
        }
    };
    let pid = child.id() as i32;
    CHILD.store(pid, Ordering::SeqCst);
    for sig in [libc::SIGTERM, libc::SIGINT, libc::SIGHUP] {
        unsafe { libc::signal(sig, forward as *const () as libc::sighandler_t) };
    }
    let mut status = 0;
    while unsafe { libc::waitpid(pid, &mut status, 0) } < 0 && std::io::Error::last_os_error().raw_os_error() == Some(libc::EINTR) {}
    release(fd);
    if libc::WIFSIGNALED(status) { 128 + libc::WTERMSIG(status) } else { libc::WEXITSTATUS(status) }
}

/// CIV3R_JOBS, or one per CPU this process may run on.
pub fn jobs() -> usize {
    match std::env::var("CIV3R_JOBS") {
        Ok(v) if !v.is_empty() => v.parse().expect("CIV3R_JOBS is a number"),
        _ => std::thread::available_parallelism().map_or(4, |n| n.get()),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn scratch(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("civ3r-heavy-test-{}-{name}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        dir
    }

    fn ended_pid() -> i32 {
        let mut child = std::process::Command::new("true").spawn().unwrap();
        child.wait().unwrap();
        child.id() as i32
    }

    #[test]
    fn a_waiter_that_takes_the_lock_is_listed_once_as_the_holder() {
        let dir = scratch("waiter");
        let waiting = Entry { sessions: vec!["s1".into()], ..Entry::mine("golden check build", false) };
        register(&dir, &waiting);
        let listed = entries_in(&dir);
        assert_eq!((listed.len(), listed[0].holding, &listed[0].sessions[..]), (1, false, &["s1".to_owned()][..]));
        let holding = Entry { holding: true, ..waiting };
        register(&dir, &holding);
        assert_eq!(entries_in(&dir), [holding]);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn entries_of_processes_that_ended_are_removed() {
        let dir = scratch("stale");
        let pid = ended_pid();
        register(&dir, &Entry { pid, ..Entry::mine("killed", true) });
        std::fs::write(dir.join(format!("{pid}.tmp")), "state waiting\n").unwrap();
        register(&dir, &Entry::mine("live", false));
        let live = entries_in(&dir);
        assert_eq!(live.len(), 1);
        assert_eq!(live[0].what, "live");
        let mut left: Vec<_> = std::fs::read_dir(&dir).unwrap().map(|f| f.unwrap().file_name().into_string().unwrap()).collect();
        left.sort();
        assert_eq!(left, [std::process::id().to_string()]);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn an_entry_whose_pid_another_process_has_now_is_removed() {
        let dir = scratch("reused");
        let mine = Entry::mine("live", true);
        assert!(!mine.start.is_empty());
        register(&dir, &Entry { start: "1".into(), ..Entry::mine("before", true) });
        assert!(entries_in(&dir).is_empty());
        assert!(std::fs::read_dir(&dir).unwrap().next().is_none());
        register(&dir, &mine);
        assert_eq!(entries_in(&dir), [mine]);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn an_entry_reads_back_as_written() {
        let e = Entry { pid: 7, start: "12345".into(), holding: true, what: "civ3-tester --suites overrides".into(), cwd: "/a b".into(), since: 1_800_000_000, sessions: vec!["x".into(), "y".into()] };
        assert_eq!(Entry::parse(7, &e.text()), e);
    }

    fn proc(pid: i32, ppid: i32, owner: Option<i32>) -> Proc {
        Proc { pid, ppid, owner, rss_kib: 0, name: String::new() }
    }

    #[test]
    fn a_run_is_the_holders_descendants_and_what_its_environment_names() {
        let all = [
            proc(1, 0, None),
            proc(10, 1, None),    // the agent's shell
            proc(100, 10, None),  // the holder
            proc(101, 100, Some(100)),
            proc(102, 101, Some(100)),
            proc(103, 1, Some(100)), // left the tree by setsid
            proc(104, 103, None),    // its child, the environment cleared
            proc(105, 100, None),    // the holder's child, the environment cleared
            proc(200, 1, Some(300)), // another run's
            proc(201, 10, None),
        ];
        let mut run = run_of(&all, &[100], &[100], &[]);
        run.sort();
        assert_eq!(run, [101, 102, 103, 104, 105]);
        let mut spared = run_of(&all, &[100], &[100], &[102]);
        spared.sort();
        assert_eq!(spared, [101, 103, 104, 105]);
        assert_eq!(lineage(&all, 102), [102, 101, 100, 10]);
    }

    /// A gate's jobs' processes name the gate, whose lock they hold, and leave
    /// the job's tree when their parent ends first.
    #[test]
    fn a_gate_ends_what_its_jobs_left_behind() {
        let all = [
            proc(1, 0, None),
            proc(100, 1, None),        // the gate, which holds the lock
            proc(110, 100, Some(100)), // a job: ctest
            proc(111, 110, Some(100)), // its test
            proc(112, 1, Some(100)),   // a test its ctest left when it ended
            proc(113, 112, Some(100)), // that test's game
            proc(120, 100, Some(100)), // another job, still running
            proc(200, 1, Some(300)),   // another run's
        ];
        let mut jobs = run_of(&all, &[110], &[110], &[100]);
        jobs.sort();
        assert_eq!(jobs, [111]);
        let mut left = run_of(&all, &[110], &[110, 100], &[100]);
        left.sort();
        assert_eq!(left, [111, 112, 113, 120]);
    }

    const MEMINFO: &str = "MemTotal:       65011712 kB\nMemFree:         8000000 kB\nMemAvailable:   52000000 kB\nBuffers:            1234 kB\nSwapTotal:       7340028 kB\n";
    const PRESSURE: &str = "some avg10=12.50 avg60=3.00 avg300=1.00 total=12873064\nfull avg10=45.25 avg60=2.00 avg300=0.50 total=11933708\n";

    /// The walk to CIV3R_HEAVY_OWNER, which is how a step of a build that holds
    /// the lock has it where the descriptor is closed (macOS's ninja).
    #[test]
    fn a_process_parent_is_found() {
        assert_eq!(parent_of(unsafe { libc::getpid() }), unsafe { libc::getppid() });
    }

    #[test]
    fn the_memory_files_are_read() {
        assert_eq!(parse_meminfo(MEMINFO), Some((65_011_712, 52_000_000)));
        assert_eq!(parse_meminfo("MemTotal: 10 kB\n"), None);
        assert_eq!(parse_pressure(PRESSURE), Some(45.25));
        // Before Linux 5.13 the `full` line had no meaning for memory and may be absent.
        assert_eq!(parse_pressure("some avg10=1.00 avg60=0.00 avg300=0.00 total=1\n"), None);
    }

    #[test]
    fn the_default_limits_scale_with_the_machine() {
        // SAFETY: no other test reads these.
        unsafe {
            for v in ["CIV3R_MEM_FLOOR_MB", "CIV3R_MEM_PRESSURE", "CIV3R_DISK_FLOOR_MB"] {
                std::env::remove_var(v);
            }
        }
        assert_eq!(limits(Some(65_011_712)), Limits { memory_floor_kib: 3_250_585, pressure: 40.0, disk_floor_kib: 4 * 1024 * 1024 });
        assert_eq!(limits(Some(8 * 1024 * 1024)).memory_floor_kib, 1024 * 1024);
        assert_eq!(limits(None).memory_floor_kib, 0);
    }

    #[test]
    fn a_run_ends_only_when_a_limit_holds_for_every_recent_sample() {
        let l = Limits { memory_floor_kib: 3_000_000, pressure: 40.0, disk_floor_kib: 0 };
        let s = |available: u64, pressure: f64| Sample { available_kib: Some(available), pressure: Some(pressure) };
        assert_eq!(verdict(&l, &[s(1, 90.0), s(1, 90.0)]), None);
        assert_eq!(verdict(&l, &[s(2_000_000, 0.0), s(5_000_000, 0.0), s(2_000_000, 0.0)]), None);
        let low = verdict(&l, &[s(9_000_000, 0.0), s(2_900_000, 0.0), s(2_000_000, 0.0), s(1_048_576, 0.0)]).unwrap();
        assert!(low.contains("MemAvailable") && low.contains("2.8 GiB, 1.9 GiB, 1.0 GiB"), "{low}");
        let pressed = verdict(&l, &[s(9_000_000, 41.0), s(9_000_000, 60.0), s(9_000_000, 70.5)]).unwrap();
        assert!(pressed.contains("41.0, 60.0, 70.5 %"), "{pressed}");
        assert_eq!(verdict(&l, &[s(9_000_000, 41.0), s(9_000_000, 30.0), s(9_000_000, 70.5)]), None);
        // A signal that can't be read, or is off, never ends a run.
        let unread = Sample { available_kib: None, pressure: None };
        assert_eq!(verdict(&l, &[unread; 3]), None);
        let off = Limits { memory_floor_kib: 0, pressure: 0.0, disk_floor_kib: 0 };
        assert_eq!(verdict(&off, &[s(0, 100.0); 3]), None);
    }

    #[test]
    fn the_disk_floor_names_the_first_filesystem_under_it() {
        let free = [(PathBuf::from("/tmp"), Some(9_000_000)), (PathBuf::from("/gone"), None), (PathBuf::from("/home"), Some(300_000)), (PathBuf::from("/b"), Some(1))];
        assert_eq!(short_of(4 * 1024 * 1024, &free), Some((PathBuf::from("/home"), 300_000)));
        assert_eq!(short_of(200_000, &free), Some((PathBuf::from("/b"), 1)));
        assert_eq!(short_of(0, &free), None);
        // A path that doesn't exist yet is judged by the filesystem it would be made on.
        assert!(free_kib(&std::env::temp_dir().join("not/made/yet")).is_some());
    }

    #[test]
    fn the_drain_marker_says_who_asked() {
        let dir = scratch("drain");
        std::fs::create_dir_all(&dir).unwrap();
        let marker = dir.join("drain");
        assert_eq!(drain_in(&marker), None);
        mark_drain(&marker).unwrap();
        let who = drain_in(&marker).unwrap();
        assert!(who.starts_with(&format!("pid {} at ", std::process::id())), "{who}");
        assert_eq!(describe_drain("pid 9\nsince 0\ncwd /w\nsession s\n"), format!("pid 9 at {} in /w [session s]", hhmm(0)));
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
