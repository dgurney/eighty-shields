//! The machine's lock for heavy work (and tools/tests/heavy.sh's): one run at a time holds it and uses every
//! CPU, at the lowest priority; another waits for it. It is an flock, which the
//! kernel lets go of when the last process holding it ends, however it ends.
//!
//! Beside it, the register (`Entry`) has a file per process that holds the lock or
//! waits for it, which tools/hooks/stop-hook.sh reads to keep an agent from ending
//! its turn while its run is queued or going.

use std::ffi::CString;
use std::path::{Path, PathBuf};

fn lock_path() -> String {
    format!("/tmp/civ3r-heavy-{}.lock", unsafe { libc::getuid() })
}

fn register_dir() -> PathBuf {
    PathBuf::from(format!("/tmp/civ3r-heavy-{}.d", unsafe { libc::getuid() }))
}

/// What names the agent session a process runs for: Claude Code and Codex give it
/// to every command they run.
const SESSION_VARS: [&str; 2] = ["CLAUDE_CODE_SESSION_ID", "CODEX_THREAD_ID"];

/// A process that holds the lock or waits for it: the file `<pid>` in the register,
/// of `key value` lines. The process removes it when it lets go; one that ends
/// without letting go (killed, or `golden lock`, which becomes its command) leaves
/// it, and whoever reads the register next removes it.
#[derive(Debug, PartialEq)]
pub struct Entry {
    pub pid: i32,
    pub holding: bool,
    pub what: String,
    pub cwd: String,
    /// Seconds since the epoch at which it began to wait or took the lock.
    pub since: i64,
    pub sessions: Vec<String>,
}

impl Entry {
    fn mine(what: &str, holding: bool) -> Entry {
        Entry {
            pid: unsafe { libc::getpid() },
            holding,
            what: what.replace('\n', " "),
            cwd: std::env::current_dir().map(|d| d.display().to_string()).unwrap_or_default(),
            since: unsafe { libc::time(std::ptr::null_mut()) },
            sessions: SESSION_VARS.iter().filter_map(|v| std::env::var(v).ok()).filter(|s| !s.is_empty()).collect(),
        }
    }

    fn text(&self) -> String {
        let mut text = format!("state {}\nwhat {}\ncwd {}\nsince {}\n", if self.holding { "holding" } else { "waiting" }, self.what, self.cwd, self.since);
        for s in &self.sessions {
            text += &format!("session {s}\n");
        }
        text
    }

    fn parse(pid: i32, text: &str) -> Entry {
        let mut e = Entry { pid, holding: false, what: String::new(), cwd: String::new(), since: 0, sessions: Vec::new() };
        for line in text.lines() {
            let (key, value) = line.split_once(' ').unwrap_or((line, ""));
            match key {
                "state" => e.holding = value == "holding",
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
fn register(dir: &Path, e: &Entry) {
    use std::os::unix::fs::DirBuilderExt;
    std::fs::DirBuilder::new().recursive(true).mode(0o700).create(dir).expect("cannot make the heavy lock's register");
    let tmp = dir.join(format!("{}.tmp", e.pid));
    std::fs::write(&tmp, e.text()).expect("cannot write to the heavy lock's register");
    std::fs::rename(&tmp, dir.join(e.pid.to_string())).expect("cannot write to the heavy lock's register");
}

fn alive(pid: i32) -> bool {
    unsafe { libc::kill(pid, 0) == 0 || std::io::Error::last_os_error().raw_os_error() == Some(libc::EPERM) }
}

/// The live entries in `dir`, the holder first; it removes those of processes that ended.
fn entries_in(dir: &Path) -> Vec<Entry> {
    let mut all = Vec::new();
    for file in std::fs::read_dir(dir).into_iter().flatten().flatten() {
        let name = file.file_name().to_string_lossy().into_owned();
        let Ok(pid) = name.split('.').next().unwrap_or("").parse::<i32>() else { continue };
        if !alive(pid) {
            let _ = std::fs::remove_file(file.path());
        } else if !name.contains('.') {
            if let Ok(text) = std::fs::read_to_string(file.path()) {
                all.push(Entry::parse(pid, &text));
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

fn parent_of(pid: i32) -> i32 {
    let Ok(stat) = std::fs::read_to_string(format!("/proc/{pid}/stat")) else { return 0 };
    stat.rsplit_once(')').and_then(|(_, rest)| rest.split_whitespace().nth(1)?.parse().ok()).unwrap_or(0)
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
    let path = CString::new(lock_path()).unwrap();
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

/// The lock, held until `release`; -1 where this process had it already.
pub fn acquire(what: &str) -> i32 {
    if held() {
        return -1;
    }
    let path = CString::new(lock_path()).unwrap();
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
        // Absolute, unlike nice(), whose -1 result needs errno (named differently on each libc) to tell from a nice of -1.
        libc::setpriority(libc::PRIO_PROCESS as _, 0, 19);
        fd
    }
}

/// Lets go of what `acquire` took.
pub fn release(fd: i32) {
    if fd >= 0 {
        unsafe {
            std::env::remove_var(ENV);
            std::env::remove_var(ENV_OWNER);
            let _ = std::fs::remove_file(register_dir().join(libc::getpid().to_string()));
            libc::close(fd);
        }
    }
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
    fn an_entry_reads_back_as_written() {
        let e = Entry { pid: 7, holding: true, what: "civ3-tester --suites overrides".into(), cwd: "/a b".into(), since: 1_800_000_000, sessions: vec!["x".into(), "y".into()] };
        assert_eq!(Entry::parse(7, &e.text()), e);
    }
}
