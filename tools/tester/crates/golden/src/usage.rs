//! Child-process resource accounting, enabled only for a requested profile.

use std::io::Read;
use std::os::unix::process::ExitStatusExt;
use std::process::{Command, ExitStatus, Output, Stdio};
use std::sync::Mutex;
use std::time::Instant;

static LOG: Mutex<()> = Mutex::new(());

pub fn peak_rss_kib(r: &libc::rusage) -> libc::c_long {
    // XNU's getrusage(2) reports bytes; Linux and the BSDs report KiB.
    #[cfg(target_vendor = "apple")]
    { r.ru_maxrss / 1024 }
    #[cfg(not(target_vendor = "apple"))]
    { r.ru_maxrss }
}

fn record(label: &str, command: &str, wall: f64, r: &libc::rusage) -> std::io::Result<()> {
    use std::io::Write;
    let Some(dir) = std::env::var_os("CIV3R_PROFILE") else { return Ok(()) };
    std::fs::create_dir_all(&dir)?;
    let _guard = LOG.lock().unwrap();
    let path = std::path::Path::new(&dir).join(format!("process-{}.tsv", std::process::id()));
    let new = !path.exists();
    let mut f = std::fs::OpenOptions::new().create(true).append(true).open(path)?;
    if new { writeln!(f, "phase\twall_s\tuser_s\tsystem_s\tlargest_process_rss_kib\tminor_faults\tmajor_faults\tcommand")?; }
    let seconds = |t: libc::timeval| t.tv_sec as f64 + t.tv_usec as f64 * 1e-6;
    writeln!(f, "{label}\t{wall:.9}\t{:.9}\t{:.9}\t{}\t{}\t{}\t{}", seconds(r.ru_utime), seconds(r.ru_stime), peak_rss_kib(r), r.ru_minflt, r.ru_majflt, command.replace(['\t', '\n'], " "))
}

fn wait(child: &std::process::Child, label: &str, command: &str, start: Instant) -> std::io::Result<ExitStatus> {
    let mut status = 0;
    let mut usage = unsafe { std::mem::zeroed::<libc::rusage>() };
    loop {
        if unsafe { libc::wait4(child.id() as i32, &mut status, 0, &mut usage) } >= 0 { break; }
        let err = std::io::Error::last_os_error();
        if err.raw_os_error() != Some(libc::EINTR) { return Err(err); }
    }
    record(label, command, start.elapsed().as_secs_f64(), &usage)?;
    Ok(ExitStatus::from_raw(status))
}

pub fn status(cmd: &mut Command, label: &str) -> std::io::Result<ExitStatus> {
    if std::env::var_os("CIV3R_PROFILE").is_none() { return cmd.status(); }
    let command = format!("{cmd:?}");
    let start = Instant::now();
    let child = cmd.spawn()?;
    wait(&child, label, &command, start)
}

pub fn output(cmd: &mut Command, label: &str) -> std::io::Result<Output> {
    if std::env::var_os("CIV3R_PROFILE").is_none() { return cmd.output(); }
    let command = format!("{cmd:?}");
    let start = Instant::now();
    let mut child = cmd.stdout(Stdio::piped()).stderr(Stdio::piped()).spawn()?;
    let mut stdout = child.stdout.take().unwrap();
    let mut stderr = child.stderr.take().unwrap();
    std::thread::scope(|scope| {
        let a = scope.spawn(move || { let mut b = Vec::new(); stdout.read_to_end(&mut b).map(|_| b) });
        let b = scope.spawn(move || { let mut b = Vec::new(); stderr.read_to_end(&mut b).map(|_| b) });
        let status = wait(&child, label, &command, start)?;
        Ok(Output { status, stdout: a.join().unwrap()?, stderr: b.join().unwrap()? })
    })
}

pub fn cache_hit(source: &std::path::Path) -> std::io::Result<()> {
    record("object-cache-hit", &source.display().to_string(), 0.0, &unsafe { std::mem::zeroed() })
}

pub fn measure<T>(label: &str, f: impl FnOnce() -> T) -> T {
    if std::env::var_os("CIV3R_PROFILE").is_none() { return f(); }
    #[cfg(not(target_os = "linux"))]
    { let _ = label; return f(); }
    #[cfg(target_os = "linux")]
    {
    let mut before = unsafe { std::mem::zeroed::<libc::rusage>() };
    let mut after = before;
    assert_eq!(unsafe { libc::getrusage(libc::RUSAGE_THREAD, &mut before) }, 0);
    let start = Instant::now();
    let result = f();
    assert_eq!(unsafe { libc::getrusage(libc::RUSAGE_THREAD, &mut after) }, 0);
    let diff = |a: libc::timeval, b: libc::timeval| libc::timeval { tv_sec: 0, tv_usec: (a.tv_sec - b.tv_sec) * 1_000_000 + a.tv_usec - b.tv_usec };
    after.ru_utime = diff(after.ru_utime, before.ru_utime);
    after.ru_stime = diff(after.ru_stime, before.ru_stime);
    after.ru_minflt -= before.ru_minflt;
    after.ru_majflt -= before.ru_majflt;
    record(label, "current thread", start.elapsed().as_secs_f64(), &after).expect("write requested resource profile");
    result
    }
}
