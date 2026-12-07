//! The process's services that the game asks of the host besides its
//! files and window: the platform's cleanup at the end of the process, the
//! debugger's output, and the ends of the process at a fatal error.

use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Mutex, OnceLock};

use crate::log::{Level, log};

pub use crate::guid::make_guid;
pub use crate::thread::attach_thread_id;

type Callback = Box<dyn FnOnce() + Send>;

static EXIT_HOOKS: Mutex<Vec<Callback>> = Mutex::new(Vec::new());
static FLUSHERS: Mutex<Vec<fn() -> bool>> = Mutex::new(Vec::new());
static ALERT: OnceLock<fn(&str, &str)> = OnceLock::new();
static INTERACTIVE: AtomicBool = AtomicBool::new(false);

// The game's executable says so as it starts: its window, message boxes and
// sound take the host's devices. Any other program that reaches SDL (a test)
// leaves them to SDL's offscreen video and dummy audio, which keeps it off
// the desktop, unless SDL_VIDEO_DRIVER or SDL_AUDIO_DRIVER names a driver.
pub fn set_interactive() {
	INTERACTIVE.store(true, Ordering::Relaxed);
}

pub fn interactive() -> bool {
	INTERACTIVE.load(Ordering::Relaxed)
}

// The platform's cleanup at the end of the process (the window's size kept,
// the session left, the instance lock let go), run in registration order by
// exit, also when the game's own exit path is skipped. Of any thread.
pub fn at_exit(cleanup: impl FnOnce() + Send + 'static) {
	EXIT_HOOKS.lock().unwrap().push(Box::new(cleanup));
}

// The process ends with `code`: the cleanup runs, nothing else does.
pub fn exit(code: u32) -> ! {
	log(Level::Info, format_args!("process exit, code {code}"));
	// A hook may register another (a service it starts for the first time),
	// which then has nothing to clean up.
	let hooks = std::mem::take(&mut *EXIT_HOOKS.lock().unwrap());
	for run in hooks {
		run();
	}
	immediate_exit(code)
}

// Streams that buffer writes for the game's files register their flush,
// which the game's exit runs before the cleanup.
pub fn at_flush(flush: fn() -> bool) {
	FLUSHERS.lock().unwrap().push(flush);
}

// Flushes every stream that writes, and the C runtime's: false where one
// failed.
pub fn flush_streams() -> bool {
	let flushers = FLUSHERS.lock().unwrap().clone();
	let mut ok = true;
	for flush in flushers {
		ok &= flush();
	}
	os::flush_stdio() && ok
}

// The end at once with `code`: no cleanup, no exit handlers (a forked
// snapshot's branch, or a refused one).
pub fn exit_at_once(code: u32) -> ! {
	os::exit_now(code)
}

fn immediate_exit(code: u32) -> ! {
	os::write_coverage();
	os::exit_now(code)
}

// How a warning reaches a player outside the game's own screens (a host's
// message box): the window registers it once it can show one.
pub fn set_alert(show: fn(title: &str, text: &str)) {
	let _ = ALERT.set(show);
}

// A warning for the player, shown where a box can be; the caller logs it.
pub fn alert(title: &str, text: &str) {
	if let Some(show) = ALERT.get() {
		show(title, text);
	}
}

// The open files allowed raised to the most the host allows (on macOS
// OPEN_MAX): the unit animations stay open together, some 270 files, past
// macOS's default of 256. A warning where it cannot.
#[cfg(unix)]
pub fn raise_open_file_limit() {
	use rustix::process::{Resource, getrlimit, setrlimit};
	// None is no limit.
	let at_least = |current: Option<u64>, wanted: Option<u64>| match (current, wanted) {
		(None, _) => true,
		(Some(_), None) => false,
		(Some(current), Some(wanted)) => current >= wanted,
	};
	let mut limit = getrlimit(Resource::Nofile);
	#[cfg(not(target_vendor = "apple"))]
	let wanted = limit.maximum;
	// sys/syslimits.h's OPEN_MAX.
	#[cfg(target_vendor = "apple")]
	let wanted = Some(limit.maximum.map_or(10_240, |most| most.min(10_240)));
	if at_least(limit.current, wanted) {
		return;
	}
	limit.current = wanted;
	if let Err(error) = setrlimit(Resource::Nofile, limit) {
		log(
			Level::Warn,
			format_args!(
				"cannot raise the open file limit to {}: {error}",
				wanted.map_or_else(|| "unlimited".to_owned(), |n| n.to_string())
			),
		);
	}
}

// A debug text of the game's, which the original sent to an attached
// debugger (OutputDebugStringA) and the log takes instead.
pub fn debug_output(text: &[u8]) {
	let end = text
		.iter()
		.rposition(|b| !matches!(b, b'\r' | b'\n'))
		.map_or(0, |i| i + 1);
	if end != 0 && crate::log::enabled(Level::Info) {
		let mut message = b"game: ".to_vec();
		message.extend_from_slice(&text[..end]);
		message.truncate(4_095);
		crate::log::bytes(Level::Info, &message);
	}
}

// The end of the process at a fatal error of the C runtime's (_amsg_exit,
// 0x0064caf8): its number and its message, which the original shows before
// it exits with 255.
pub fn runtime_error(number: u32, text: &[u8]) -> ! {
	if crate::log::enabled(Level::Error) {
		let mut message = format!("C runtime error {number}: ").into_bytes();
		message.extend_from_slice(text.split(|&byte| byte == 0).next().unwrap());
		message.truncate(4_095);
		crate::log::bytes(Level::Error, &message);
	}
	exit(255)
}

#[allow(unsafe_code)]
mod os {
	// _exit: the end without the C runtime's exit handlers, which belong to
	// the game's exit path, not to this one.
	pub(super) fn exit_now(code: u32) -> ! {
		// SAFETY: _exit takes any status and does not return.
		unsafe { libc::_exit(code as libc::c_int) }
	}

	// _exit skips the exit handler of an instrumented build's profiler
	// runtime (tools/tests/coverage.sh's build), which writes the counters:
	// they are written here.
	#[cfg(civ3_coverage)]
	pub(super) fn write_coverage() {
		unsafe extern "C" {
			fn __llvm_profile_write_file() -> std::ffi::c_int;
		}
		// SAFETY: the profiler runtime that -Cinstrument-coverage links
		// defines it; it takes no arguments and only writes the profile.
		unsafe { __llvm_profile_write_file() };
	}

	#[cfg(not(civ3_coverage))]
	pub(super) fn write_coverage() {}

	pub(super) fn flush_stdio() -> bool {
		// SAFETY: fflush(NULL) flushes every open C stream.
		unsafe { libc::fflush(std::ptr::null_mut()) == 0 }
	}
}
