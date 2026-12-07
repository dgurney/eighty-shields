//! Whole-buffer ownership for the interface's short-lived allocation
//! arenas: a memory arena's constructor, destructor, reset and resize.

use crate::arena::{Arena, ArenaAt, ArenaRef};
use crate::state::EngineState;

/// No buffer, nothing taken from it.
pub fn arena_initialize(arena: &mut Arena) {
	arena.flags = 0;
	arena.next = None;
	arena.buffer = None;
	arena.free = 0;
	arena.size = 0;
}

impl Arena {
	/// The constructor: its vtable, no buffer.
	pub fn new() -> Self {
		let mut arena = Arena {
			vtable: Arena::CLASS_VTABLE,
			..Arena::default()
		};
		arena_initialize(&mut arena);
		arena
	}

	/// The destructor: its buffer freed (`reset`).
	pub fn destruct(&mut self) {
		self.reset();
	}

	/// Its buffer freed and its accounting cleared.
	pub fn reset(&mut self) {
		if self.buffer.is_some() {
			self.buffer = None;
		}
		arena_initialize(self);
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

/// 0x005f7880: the arena destroyed, and taken out of the engine state's
/// arenas when the low flag bit is set.
pub fn arena_delete(es: &mut EngineState, arena: ArenaRef, flags: u32) -> ArenaRef {
	es.arenas[arena].destruct();
	if flags & 1 != 0 {
		es.arenas.remove(arena);
	}
	arena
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
