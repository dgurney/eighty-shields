//! The game's one-instance lock (`instance_lock`): held against other
//! processes on the same overlay but not on another, kept by a forked
//! child that takes its own in the overlay it moves to, as a prefix
//! replay's branch does, and let go however its holder ends. The test runs
//! in a child process of the test binary, with a runtime folder of its own.
//! The copies of the game it contends with are fresh runs of the test
//! binary, which write what they found to a file (a test binary may run
//! each test in a process of its own, which keeps the test's exit status
//! and output to itself), and a forked child that holds the lock until it
//! is killed.

use std::env;
use std::path::{Path, PathBuf};
use std::process::Command;

use civ3_core::instance_lock;

const NAME: &[u8] = b"testlock";
/// What a child of the test binary does: "main" or "try".
const ROLE: &str = "CIV3_INSTANCE_LOCK_ROLE";
const ROOT: &str = "CIV3_INSTANCE_LOCK_ROOT";
const OVERLAY: &str = "CIV3_INSTANCE_LOCK_OVERLAY";
/// Where a "try" child writes whether it took the lock.
const RESULT: &str = "CIV3_INSTANCE_LOCK_RESULT";

fn bytes(path: &Path) -> &[u8] {
	path.as_os_str().as_encoded_bytes()
}

fn child(role: &str) -> Command {
	let mut command = Command::new(env::current_exe().unwrap());
	command
		.args([
			"--exact",
			"instance_lock",
			"--nocapture",
			"--test-threads=1",
		])
		.env(ROLE, role);
	command
}

/// Whether another process takes the lock of `overlay`, its result written
/// in `root`.
#[cfg(unix)]
fn child_can_acquire(root: &Path, overlay: &Path) -> bool {
	let result = root.join(format!("result-{}", std::process::id()));
	let _ = std::fs::remove_file(&result);
	let status = child("try")
		.env(OVERLAY, overlay)
		.env(RESULT, &result)
		.status()
		.unwrap();
	assert!(
		status.success(),
		"the child trying the lock failed: {status}"
	);
	let got = std::fs::read(&result).unwrap();
	std::fs::remove_file(&result).unwrap();
	got == b"1"
}

#[cfg(unix)]
fn is_empty(dir: &Path) -> bool {
	std::fs::read_dir(dir).unwrap().next().is_none()
}

#[test]
fn instance_lock() {
	match env::var(ROLE).as_deref() {
		Ok("try") => {
			let overlay = PathBuf::from(env::var_os(OVERLAY).unwrap());
			let got = instance_lock::acquire(NAME, bytes(&overlay));
			if got {
				instance_lock::release();
			}
			let result = env::var_os(RESULT).unwrap();
			std::fs::write(result, if got { "1" } else { "0" }).unwrap();
			return;
		}
		Ok("main") => return contend(&PathBuf::from(env::var_os(ROOT).unwrap())),
		_ => {}
	}
	let root = env::temp_dir().join(format!("civ3-instance-lock-test-{}", std::process::id()));
	let _ = std::fs::remove_dir_all(&root);
	for dir in ["overlay_a", "overlay_b", "runtime"] {
		std::fs::create_dir_all(root.join(dir)).unwrap();
	}
	let status = child("main")
		.env(ROOT, &root)
		.env("XDG_RUNTIME_DIR", root.join("runtime"))
		.status()
		.unwrap();
	std::fs::remove_dir_all(&root).unwrap();
	assert!(status.success(), "the lock's checks failed: {status}");
}

#[cfg(windows)]
fn contend(root: &Path) {
	let overlay = std::fs::canonicalize(root.join("overlay_a")).unwrap();
	assert!(instance_lock::acquire(NAME, bytes(&overlay)));
	instance_lock::release();
	assert!(instance_lock::acquire(NAME, bytes(&overlay)));
	instance_lock::release();
}

/// Waits for the child forked as `pid`: its wait status.
#[cfg(unix)]
fn wait(pid: libc::pid_t) -> libc::c_int {
	let mut status = 0;
	// SAFETY: waits for a child this process forked.
	while unsafe { libc::waitpid(pid, &mut status, 0) } < 0 {
		assert_eq!(
			std::io::Error::last_os_error().kind(),
			std::io::ErrorKind::Interrupted
		);
	}
	status
}

/// Runs `child` in a forked child, which ends with _exit: 0 where `child`
/// gives true. This process runs one test, so the fork's child has every
/// thread that holds the lock's state.
#[cfg(unix)]
fn fork(child: impl FnOnce() -> bool) -> libc::pid_t {
	// SAFETY: the child calls only what takes no lock another thread holds
	// at the fork, and ends with _exit.
	let pid = unsafe { libc::fork() };
	if pid == 0 {
		let ok = std::panic::catch_unwind(std::panic::AssertUnwindSafe(child));
		// SAFETY: ends the forked child without the parent's exit handlers.
		unsafe { libc::_exit(if matches!(ok, Ok(true)) { 0 } else { 1 }) };
	}
	assert!(pid > 0, "fork failed");
	pid
}

#[cfg(unix)]
fn contend(root: &Path) {
	let a = std::fs::canonicalize(root.join("overlay_a")).unwrap();
	let b = std::fs::canonicalize(root.join("overlay_b")).unwrap();
	let runtime = root.join("runtime");

	// Holding the lock blocks a second process on the same overlay, not on
	// another.
	assert!(instance_lock::acquire(NAME, bytes(&a)));
	assert!(instance_lock::descriptor() >= 0);
	assert!(!child_can_acquire(root, &a));
	assert!(child_can_acquire(root, &b));

	// Moving the lock in a forked child keeps the parent's lock held and
	// locks the new overlay.
	let moved = fork(|| {
		instance_lock::move_to_overlay(bytes(&b));
		let a_blocked = !child_can_acquire(root, &a);
		let b_blocked = !child_can_acquire(root, &b);
		instance_lock::release();
		a_blocked && b_blocked
	});
	let status = wait(moved);
	assert!(
		libc::WIFEXITED(status) && libc::WEXITSTATUS(status) == 0,
		"the forked child's moved lock: {status:#x}"
	);

	instance_lock::release();
	assert_eq!(instance_lock::descriptor(), -1);
	assert!(child_can_acquire(root, &a));

	// Killing a holder with SIGKILL releases the lock at once and, on Linux,
	// leaves no lock file behind in XDG_RUNTIME_DIR. The holder is forked
	// while this process holds no lock, so it takes its own.
	let mut ends = [0; 2];
	// SAFETY: makes a pipe of two new descriptors.
	assert_eq!(unsafe { libc::pipe(ends.as_mut_ptr()) }, 0);
	let [read_end, write_end] = ends;
	let holder = fork(|| {
		let held = [b'0' + u8::from(instance_lock::acquire(NAME, bytes(&a)))];
		// SAFETY: writes one byte to the pipe's end, then waits to be killed.
		unsafe {
			libc::write(write_end, held.as_ptr().cast(), 1);
			loop {
				libc::pause();
			}
		}
	});
	let mut held = [0u8];
	// SAFETY: reads one byte from the pipe's other end, then closes both.
	unsafe {
		libc::close(write_end);
		assert_eq!(libc::read(read_end, held.as_mut_ptr().cast(), 1), 1);
		libc::close(read_end);
	}
	assert_eq!(held, *b"1", "the holder took the lock");
	assert!(!instance_lock::acquire(NAME, bytes(&a)));
	// SAFETY: kills the holder this process forked.
	assert_eq!(unsafe { libc::kill(holder, libc::SIGKILL) }, 0);
	let status = wait(holder);
	assert!(libc::WIFSIGNALED(status) && libc::WTERMSIG(status) == libc::SIGKILL);
	#[cfg(target_os = "linux")]
	assert!(is_empty(&runtime));
	assert!(instance_lock::acquire(NAME, bytes(&a)));
	instance_lock::release();
	assert!(is_empty(&runtime));
}
