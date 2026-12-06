//! `civ3-slot [--slots=<n|all> | --first] [--test] [--] command [args ...]`
//! runs a command in slots of the shared pool (one by default), which it
//! inherits, at nice 19 while the pool is on. CMake's compiles, links and
//! tests run through it; `--test` says when a test got its slots, which
//! starts the test's time limit.

#[cfg(unix)]
fn main() {
	use std::os::unix::ffi::OsStrExt;
	use std::os::unix::process::CommandExt;
	use std::process::{Command, exit};

	use civ3_slot::{Request, Slots};
	use rustix::io::FdFlags;

	fn usage() -> ! {
		eprintln!("usage: civ3-slot [--slots=<n|all> | --first] [--test] [--] command [args ...]");
		exit(2)
	}

	let args: Vec<_> = std::env::args_os().skip(1).collect();
	let mut args = &args[..];
	let mut request = Request::ONE;
	if let Some(value) = args
		.first()
		.and_then(|arg| arg.as_bytes().strip_prefix(b"--slots="))
	{
		request = str::from_utf8(value)
			.ok()
			.and_then(|value| value.parse().ok())
			.unwrap_or_else(|| usage());
		args = &args[1..];
	}
	if request == Request::ONE && args.first().is_some_and(|arg| arg == "--first") {
		request = Request::First;
		args = &args[1..];
	}
	let test = args.first().is_some_and(|arg| arg == "--test");
	if test {
		args = &args[1..];
	}
	if args.first().is_some_and(|arg| arg == "--") {
		args = &args[1..];
	}
	let Some((program, args)) = args.split_first() else {
		usage()
	};

	let slots = match Slots::acquire(request, || false) {
		Ok(slots) => slots.expect("a wait that is never cancelled ends with the slots"),
		Err(error) => {
			eprintln!("civ3-slot: acquire slots: {error}");
			exit(1)
		}
	};
	for fd in slots.fds() {
		if let Err(error) = rustix::io::fcntl_setfd(fd, FdFlags::empty()) {
			eprintln!("civ3-slot: inherit slot: {error}");
			exit(1)
		}
	}
	if !slots.fds().is_empty() {
		// Pooled jobs leave the CPUs to the desktop first. A job that keeps
		// its priority runs all the same.
		let _ = rustix::process::setpriority_process(None, 19);
	}
	if test {
		eprintln!("civ3-slot: test started");
	}
	let error = Command::new(program).args(args).exec();
	eprintln!("civ3-slot: {}: {error}", program.display());
	exit(if error.kind() == std::io::ErrorKind::NotFound {
		127
	} else {
		126
	})
}

#[cfg(not(unix))]
fn main() {
	eprintln!("civ3-slot: the shared pool needs a Unix host");
	std::process::exit(2)
}
