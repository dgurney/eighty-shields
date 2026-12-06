//! The modal loops and pumps the game is in on the current thread, for the
//! controller's idle report: the game enters one as its modal loop or pump
//! starts and leaves it as it returns. Their identities (the original's
//! function addresses) are stable across builds.

use std::cell::RefCell;
use std::marker::PhantomData;

thread_local! {
	static SITES: RefCell<Vec<u32>> = const { RefCell::new(Vec::new()) };
}

// The game is in the function `function` until this is dropped, on this
// thread.
#[must_use]
pub struct WaitSite {
	// A scope of the thread that made it.
	_thread: PhantomData<*const ()>,
}

impl WaitSite {
	pub fn enter(function: u32) -> Self {
		SITES.with_borrow_mut(|sites| sites.push(function));
		Self {
			_thread: PhantomData,
		}
	}
}

impl Drop for WaitSite {
	fn drop(&mut self) {
		SITES.with_borrow_mut(|sites| sites.pop());
	}
}

// The innermost four, the innermost first; 0 past the outermost.
pub(crate) fn current() -> [u32; 4] {
	SITES.with_borrow(|sites| {
		let mut out = [0; 4];
		for (slot, &site) in out.iter_mut().zip(sites.iter().rev()) {
			*slot = site;
		}
		out
	})
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn sites_nest_innermost_first() {
		let outer = WaitSite::enter(0x10);
		{
			let _inner = WaitSite::enter(0x20);
			assert_eq!(current(), [0x20, 0x10, 0, 0]);
		}
		assert_eq!(current(), [0x10, 0, 0, 0]);
		drop(outer);
		assert_eq!(current(), [0; 4]);
	}
}
