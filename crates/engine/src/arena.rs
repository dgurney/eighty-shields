//! The engine's memory arena, one buffer that objects are carved from in
//! turn, grown by 0x400 bytes at a time with realloc, and freed as a whole.
//! Objects of the classes that take an arena are made in one with
//! `operator new(size, arena)` (`arena_new`).
//!
//! In Rust the objects themselves are values of the arenas of their owner
//! states; a memory arena keeps the original's buffer and its accounting, so
//! the blocks it gives, the growths and the failures are the original's.

use civ3_base::{Fields, Handle, Vtable};

/// A pointer into a memory arena's buffer: its byte offset from the
/// buffer's start.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord)]
pub struct ArenaAt(pub u32);
civ3_base::pointer_layout!(ArenaAt);

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct Arena {
	pub vtable: Vtable,
	/// 0x04, Arena::fixed
	pub flags: u8,
	pub pad0: [u8; 0x08 - 0x05],
	/// 0x08, from malloc
	#[hash(skip)]
	pub buffer: Option<Vec<u8>>,
	/// 0x0c, where the next allocation starts
	#[hash(skip)]
	pub next: Option<ArenaAt>,
	/// 0x10, the buffer's bytes
	pub size: i32,
	/// 0x14, the bytes from next to the buffer's end
	pub free: i32,
}
/// A memory arena that an object or a list keeps a pointer to: one of the
/// engine state's memory arenas.
pub type ArenaRef = Handle<Arena>;

impl Arena {
	/// The arena does not grow: an allocation that does not fit fails.
	pub const fixed: u8 = 0x01;
	/// What each growth adds to the buffer.
	pub const growth: i32 = 0x400;
}

/// What `operator new(size, arena)` gives: a block of the arena's buffer,
/// or one of the heap's.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Block {
	Arena { arena: ArenaRef, at: ArenaAt },
	Heap,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(civ3_base::original_offset!(Arena, "buffer"), 0x08);
		assert_eq!(civ3_base::original_offset!(Arena, "free"), 0x14);
		assert_eq!(Arena::LAYOUT.size, 0x18);
	}
}
