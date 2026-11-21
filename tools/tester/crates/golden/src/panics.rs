//! What a panic ends the workspace's programs with: `civ3-tester`, `recomp`, `civ3-golden`
//! and `ranges-print` call [`exit_on_panic`] first.

/// Makes a panic end the process with status 101, after the default hook has printed
/// what panicked and where: what an unwinding panic of the main thread ends it with.
///
/// A panic is how these programs refuse their input (an overrides.toml entry that
/// kept.toml predates, an import that has no stub, a state that no game makes) and how
/// they stop at a bug of their own; either way its message is what to read. The release
/// profile aborts on a panic (Cargo.toml), and an abort raises SIGABRT, which the
/// system's handler answers with a core dump. The tester's process holds gigabytes of
/// guest regions, translation caches and compiled code, and its workers, forked from one
/// state, meet the same refusal at once: one mistake in an entry dumped a core per
/// worker, and their compression stalled the machine for minutes. A worker that panics
/// ends with this status too, which the run reports with its message
/// (crates/tester/src/work.rs).
///
/// `_exit` rather than `exit`: other threads may still run, and the static destructors
/// of the code under test are not to run in a process stopped in the middle of a test.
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
