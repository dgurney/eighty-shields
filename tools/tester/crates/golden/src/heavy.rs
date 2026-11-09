//! The machine's lock for heavy work (and tools/tests/heavy.sh, and
//! tools/recomp/tests/heavy.py, whose file it shares): one run at a time holds it and uses every
//! CPU, at the lowest priority; another waits for it. It is an flock, which the
//! kernel lets go of when the last process holding it ends, however it ends.

use std::ffi::CString;

fn lock_path() -> String {
    format!("/tmp/civ3r-heavy-{}.lock", unsafe { libc::getuid() })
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

fn now_hhmm() -> String {
    unsafe {
        let t = libc::time(std::ptr::null_mut());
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
            let mut holder = [0u8; 4096];
            let n = libc::pread(fd, holder.as_mut_ptr().cast(), holder.len(), 0).max(0) as usize;
            let holder = String::from_utf8_lossy(&holder[..n]);
            let holder = holder.trim();
            eprintln!("waiting for the machine's heavy run to end: {}", if holder.is_empty() { "unknown" } else { holder });
            assert!(libc::flock(fd, libc::LOCK_EX) == 0, "cannot take the heavy lock");
        }
        libc::ftruncate(fd, 0);
        let text = format!("{what} (pid {}, since {})\n", libc::getpid(), now_hhmm());
        libc::pwrite(fd, text.as_ptr().cast(), text.len(), 0);
        // Children inherit it (the descriptor is not close-on-exec).
        let flags = libc::fcntl(fd, libc::F_GETFD);
        libc::fcntl(fd, libc::F_SETFD, flags & !libc::FD_CLOEXEC);
        std::env::set_var(ENV, fd.to_string());
        std::env::set_var(ENV_OWNER, libc::getpid().to_string());
        // Nice is relative: this takes it to 19 from wherever it is.
        *libc::__errno_location() = 0;
        let now = libc::nice(0);
        libc::nice(19 - now);
        fd
    }
}

/// Lets go of what `acquire` took.
pub fn release(fd: i32) {
    if fd >= 0 {
        unsafe {
            std::env::remove_var(ENV);
            std::env::remove_var(ENV_OWNER);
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
