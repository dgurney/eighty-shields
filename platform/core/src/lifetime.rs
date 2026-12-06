//! The lifetime of the game's static objects: destructors registered as the
//! objects are made run at the game's exit, the last registered first; then
//! the streams are flushed and the process ends with the exit's status.
//! A destructor that needs the game's state is the game's to run before it
//! calls exit.

use std::sync::Mutex;
use std::sync::atomic::{AtomicU32, Ordering::Relaxed};

use crate::log::{Level, log};
use crate::{process, rounds};

type Callback = Box<dyn FnOnce() + Send>;

static DESTRUCTORS: Mutex<Vec<Callback>> = Mutex::new(Vec::new());
static EXIT_STATUS: AtomicU32 = AtomicU32::new(0);

fn wrapped(callback: impl FnOnce() + Send + 'static) -> Callback {
	Box::new(move || {
		rounds::game_code_ran();
		callback();
	})
}

// A destructor for the game's exit; 0, as atexit answers.
pub fn on_exit(callback: impl FnOnce() + Send + 'static) -> i32 {
	DESTRUCTORS.lock().unwrap().push(wrapped(callback));
	0
}

// The game's exit with `status`: its destructors, last first, then the
// streams flushed and the platform's cleanup.
pub fn exit(status: u32) -> ! {
	log(
		Level::Debug,
		format_args!("native process exit, code {status}"),
	);
	EXIT_STATUS.store(status, Relaxed);
	while let Some(run) = DESTRUCTORS.lock().unwrap().pop() {
		run();
	}
	finish()
}

// Ends the process at once after the caller's own cleanup.
pub fn terminate(status: u32) -> ! {
	process::exit(status)
}

fn finish() -> ! {
	process::flush_streams();
	process::exit(EXIT_STATUS.load(Relaxed))
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::sync::Arc;

	#[test]
	fn destructors_wrap_as_game_code() {
		let order = Arc::new(Mutex::new(Vec::new()));
		let before = Arc::clone(&order);
		rounds::take(0, 0);
		on_exit(move || before.lock().unwrap().push(1));
		let run = DESTRUCTORS.lock().unwrap().pop().unwrap();
		run();
		assert_eq!(*order.lock().unwrap(), [1]);
		assert!(rounds::game_code_ran_since_take());
	}
}
