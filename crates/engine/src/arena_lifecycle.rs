//! Whole-buffer ownership for the interface's short-lived allocation
//! arenas: a memory arena's constructor, destructor, reset and resize.

use crate::arena::{Arena, ArenaAt};

impl Arena {
	/// The constructor: its vtable, no buffer.
	pub fn new() -> Self {
		Arena {
			vtable: Arena::CLASS_VTABLE,
			..Arena::default()
		}
	}

	/// The destructor: its buffer freed (`reset`).
	pub fn destruct(&mut self) {
		self.reset();
	}

	/// Its buffer freed and its accounting cleared.
	pub fn reset(&mut self) {
		self.flags = 0;
		self.next = None;
		self.buffer = None;
		self.free = 0;
		self.size = 0;
	}

	/// Its buffer made `size` bytes, from the heap (zero-filled, as the
	/// host's heap gives them): 0. The original's 1 where malloc fails has
	/// no counterpart, as a Rust allocation that fails ends the process.
	pub fn resize(&mut self, size: u32) -> u32 {
		if self.buffer.is_some() {
			self.reset();
		}
		self.buffer = Some(vec![0; size as usize]);
		self.free = size as i32;
		self.size = size as i32;
		self.next = Some(ArenaAt(0));
		0
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn resize_and_reset() {
		let mut arena = Arena::new();
		assert_eq!(arena.vtable, civ3_base::vtable!(ARENA_VTABLE));
		assert_eq!(arena.resize(0x20), 0);
		assert_eq!(
			(arena.size, arena.free, arena.next),
			(0x20, 0x20, Some(ArenaAt(0)))
		);
		arena.flags = Arena::FIXED;
		arena.reset();
		assert_eq!((arena.size, arena.free, arena.flags), (0, 0, 0));
		assert!(arena.buffer.is_none() && arena.next.is_none());
	}
}
