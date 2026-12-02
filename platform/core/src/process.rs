use std::sync::Mutex;
use std::sync::atomic::{AtomicU32, Ordering::Relaxed};

use crate::bridge::ffi;
use crate::log::{Level, fatal, log};

type Callback = Box<dyn FnOnce() + Send>;

static EXIT_HOOKS: Mutex<Vec<Callback>> = Mutex::new(Vec::new());
static DESTRUCTORS: Mutex<Vec<Callback>> = Mutex::new(Vec::new());
static EXIT_STATUS: AtomicU32 = AtomicU32::new(0);

pub(crate) fn at_process_exit(callback: impl FnOnce() + Send + 'static) {
	EXIT_HOOKS.lock().unwrap().push(Box::new(callback));
}

pub(crate) fn process_exit(code: u32) -> ! {
	log(Level::Info, format_args!("process exit, code {code}"));
	let mut hooks = EXIT_HOOKS.lock().unwrap();
	for run in hooks.drain(..) {
		run();
	}
	ffi::immediate_exit(code);
	std::process::abort()
}

pub(crate) fn start_lifetime() {
	if !ffi::register_finish() {
		fatal(format_args!("cannot register the game's process lifetime"));
	}
}

pub(crate) fn on_exit(callback: impl FnOnce() + Send + 'static) -> i32 {
	let mut callbacks = DESTRUCTORS.lock().unwrap();
	// Register one host handler per game destructor so its order relative
	// to other C++ atexit handlers is the host's normal LIFO order.
	if ffi::register_destructor() {
		callbacks.push(Box::new(callback));
		0
	} else {
		-1
	}
}

pub(crate) fn destroy_last() {
	let run = DESTRUCTORS.lock().unwrap().pop().unwrap();
	run();
}

pub(crate) fn finish_lifetime() {
	ffi::flush_streams();
	process_exit(EXIT_STATUS.load(Relaxed));
}

pub(crate) fn exit(code: u32) -> ! {
	log(
		Level::Debug,
		format_args!("native process exit, code {code}"),
	);
	EXIT_STATUS.store(code, Relaxed);
	std::process::exit(code as i32)
}

pub(crate) fn debug_output(text: &[u8]) {
	let end = text
		.iter()
		.rposition(|b| !matches!(b, b'\r' | b'\n'))
		.map_or(0, |i| i + 1);
	if end != 0 && crate::log::enabled(Level::Info) {
		let mut message = b"OutputDebugStringA: ".to_vec();
		message.extend_from_slice(&text[..end]);
		message.truncate(4_095);
		crate::log::bytes(Level::Info, &message);
	}
}

pub(crate) fn uncaught_throw(site: u32, kind: &[u8], what: &[u8]) -> ! {
	let mut message = format!("fatal: Uncaught C++ exception at {site:08x}: ").into_bytes();
	message.extend_from_slice(kind);
	message.extend_from_slice(b" (");
	message.extend_from_slice(what.split(|&byte| byte == 0).next().unwrap());
	message.push(b')');
	message.truncate(4_095);
	crate::log::bytes(Level::Error, &message);
	std::process::abort()
}

pub(crate) fn runtime_error(number: u32, text: &[u8]) -> ! {
	if crate::log::enabled(Level::Error) {
		let mut message = format!("C runtime error {number}: ").into_bytes();
		message.extend_from_slice(text.split(|&byte| byte == 0).next().unwrap());
		message.truncate(4_095);
		crate::log::bytes(Level::Error, &message);
	}
	process_exit(255)
}
