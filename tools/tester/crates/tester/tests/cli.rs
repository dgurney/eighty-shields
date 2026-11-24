//! What the program does before it does anything heavy: it answers --help, and refuses expensive tracing without --long before it waits for
//! the machine's heavy lock or compiles anything.
//!
//! The lock's order is what these show, so the lock is held for the moment this takes, by this test
//! or by the run that has it: a run that passes the check prints that it waits, and is killed there.

use std::io::{BufRead, BufReader};
use std::os::fd::AsRawFd;
use std::process::{Command, Stdio};
use std::time::Duration;

fn tester() -> Command {
    let mut c = Command::new(env!("CARGO_BIN_EXE_civ3-tester"));
    for name in ["DIFFTEST_TRACE", "DIFFTEST_FILL_TRACES", "CIV3R_HEAVY", "CIV3R_HEAVY_OWNER"] {
        c.env_remove(name);
    }
    c
}

/// Takes the machine's lock (heavy.rs) unless a run has it: either way it is held for now.
fn hold_lock() -> std::fs::File {
    let path = format!("/tmp/civ3r-heavy-{}.lock", unsafe { libc::getuid() });
    let file = std::fs::OpenOptions::new().read(true).write(true).create(true).truncate(false).open(path).unwrap();
    unsafe { libc::flock(file.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) };
    file
}

/// That the run refuses with `why` and never gets as far as the lock.
fn refused(args: &[&str], env: &[(&str, &str)], why: &str) {
    let out = tester().args(args).envs(env.iter().copied()).output().unwrap();
    let stderr = String::from_utf8_lossy(&out.stderr);
    assert_eq!(out.status.code(), Some(2), "{args:?} {env:?}: {stderr}");
    assert!(stderr.contains(why), "{args:?} {env:?}: {stderr}");
    assert!(!stderr.contains("waiting for"), "{args:?} {env:?}: {stderr}");
}

/// That the run passes the check and waits for the lock. Past the wait it would start work, if
/// a run let go of the lock just then: it is killed all the same.
fn reaches_the_lock(args: &[&str], env: &[(&str, &str)]) {
    let mut child = tester().args(args).envs(env.iter().copied()).stderr(Stdio::piped()).stdout(Stdio::null()).spawn().unwrap();
    let stderr = child.stderr.take().unwrap();
    let (tx, rx) = std::sync::mpsc::channel();
    std::thread::spawn(move || {
        let mut line = String::new();
        BufReader::new(stderr).read_line(&mut line).unwrap();
        tx.send(line).unwrap();
    });
    let line = rx.recv_timeout(Duration::from_secs(30));
    child.kill().unwrap();
    child.wait().unwrap();
    let line = line.unwrap_or_else(|_| panic!("{args:?} {env:?} neither refused nor waited"));
    assert!(line.contains("waiting for the machine's heavy run"), "{args:?} {env:?}: {line}");
}

#[test]
fn help_needs_no_compiler() {
    let out = tester().arg("--help").env("CC", "no-such-tester-compiler").env("CXX", "no-such-tester-compiler").output().unwrap();
    assert!(out.status.success());
    assert!(String::from_utf8_lossy(&out.stdout).contains("--filter"));
}

#[test]
fn mutation_resume_requires_a_valid_plant() {
    for start in ["--from=0", "--from=10000", "--from=wrong"] {
        refused(&["mutations", "unused-mutation-scratch", start], &[], "--from must name a plant");
    }
    let _held = hold_lock();
    reaches_the_lock(&["mutations", "unused-mutation-scratch", "--from=2"], &[]);
}

#[test]
fn tracing_needs_long_before_the_lock() {
    let _held = hold_lock();
    const TRACE: &str = "instruction tracing (DIFFTEST_TRACE) requires --long";
    const FILL: &str = "fill tracing (DIFFTEST_FILL_TRACES > 0) requires --long";
    refused(&["--long"], &[("DIFFTEST_TRACE", "6d7,zz")], "DIFFTEST_TRACE expects");
    refused(&[], &[("DIFFTEST_TRACE", "auto")], TRACE);
    refused(&[], &[("DIFFTEST_TRACE", "1")], TRACE);
    refused(&[], &[("DIFFTEST_TRACE", "0")], TRACE);
    refused(&[], &[("DIFFTEST_FILL_TRACES", "1")], FILL);
    refused(&["--fill-traces", "1"], &[], FILL);
    refused(&["selfcheck"], &[("DIFFTEST_FILL_TRACES", "1")], FILL);
    reaches_the_lock(&["--long"], &[("DIFFTEST_TRACE", "1")]);
    reaches_the_lock(&["--long"], &[("DIFFTEST_FILL_TRACES", "1")]);
    reaches_the_lock(&["selfcheck", "--long"], &[("DIFFTEST_FILL_TRACES", "1")]);
    // The option over the environment's.
    reaches_the_lock(&["--fill-traces", "0"], &[("DIFFTEST_FILL_TRACES", "1")]);
    for n in ["", "0", "-1"] {
        reaches_the_lock(&[], &[("DIFFTEST_FILL_TRACES", n)]);
    }
}
