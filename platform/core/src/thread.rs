use std::cell::Cell;
use std::sync::atomic::{AtomicU32, Ordering::Relaxed};

use crate::log::fatal;

thread_local! {
	static ID: Cell<u32> = const { Cell::new(0) };
}

#[cfg(test)]
pub(crate) fn current_thread_id() -> u32 {
	ID.get()
}

// The calling thread's id, which window ownership, message queues and named
// mutexes share; a host worker outside the game's threads has 0.
pub fn attach_thread_id() -> u32 {
	static NEXT_ID: AtomicU32 = AtomicU32::new(0x100);
	ID.with(|slot| {
		if slot.get() == 0 {
			slot.set(NEXT_ID.fetch_add(4, Relaxed));
		}
		slot.get()
	})
}

pub(crate) fn detach_thread_id() {
	ID.set(0);
}

pub(crate) fn start(stack_bytes: usize, job: impl FnOnce() + Send + 'static) {
	std::thread::Builder::new()
		.stack_size(stack_bytes)
		.spawn(job)
		.unwrap_or_else(|error| {
			fatal(format_args!(
				"cannot create a thread with a {stack_bytes}-byte stack: {error}"
			))
		});
}
