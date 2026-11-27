//! What a panic ends `civ3-golden` with: `main` calls [`exit_on_panic`] first.

/// Makes a panic end the process with status 101, after the default hook has printed
/// what panicked and where: what an unwinding panic of the main thread ends it with.
///
/// The release profile aborts on a panic (Cargo.toml), and an abort raises SIGABRT,
/// which the system's handler answers with a core dump. Exiting with status 101
/// prints the panic message without dumping core.
///
/// `_exit` rather than `exit`: other threads may still run, and static destructors
/// should not run in a process stopped in the middle of a panic.
pub fn exit_on_panic() {
    let report = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        report(info);
        end()
    }));
}

#[cfg(unix)]
fn end() -> ! {
    unsafe { libc::_exit(101) }
}

#[cfg(not(unix))]
fn end() -> ! {
    std::process::exit(101)
}

#[cfg(test)]
mod tests {
    /// The process that `a_panic_ends_the_process` starts: a thread of it panics. Without
    /// the hook the test harness would take the panic as the thread's end, and pass.
    #[test]
    fn panicking_child() {
        if std::env::var_os("CIV3_TEST_PANIC_CHILD").is_none() {
            return;
        }
        super::exit_on_panic();
        let _ = std::thread::spawn(|| panic!("refused for the test")).join();
        unreachable!("the panic ended the process");
    }

    /// A panic of any thread ends the process with status 101 and its message, with no
    /// signal, so no core dump, and nothing after it runs.
    #[test]
    fn a_panic_ends_the_process() {
        let out = std::process::Command::new(std::env::current_exe().unwrap())
            .args(["--exact", "panics::tests::panicking_child", "--nocapture", "--test-threads=1"])
            .env("CIV3_TEST_PANIC_CHILD", "1")
            .output()
            .unwrap();
        let (stdout, stderr) = (String::from_utf8_lossy(&out.stdout), String::from_utf8_lossy(&out.stderr));
        assert_eq!(out.status.code(), Some(101), "{stdout}\n{stderr}");
        assert!(stderr.contains("refused for the test"), "{stderr}");
        assert!(!stdout.contains("test result"), "the harness ran on: {stdout}");
    }
}
