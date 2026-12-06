//! The engine's memory helpers: the arena's allocation and
//! `operator new(size, arena)`. The arena compares sizes signed.
//!
//! The compiler inlined the engine's wrappers of the C runtime's malloc,
//! realloc and free, and in the arena's allocation the message it shows
//! before it ends the process.

use civ3_base::crt::host::exit;
use civ3_base::crt::strings::write_decimal;
use civ3_base::text::cstr;
use civ3_window::dialog::{self, Buttons, Icon};

use crate::arena::{Arena, ArenaAt, ArenaRef, Block};
use crate::graphics::snippets::append_newline;
use crate::state::EngineState;

mod source_literals {
	civ3_base::string!(pub str_aborting = b"Aborting");
	civ3_base::string!(pub str_base_size = b"Base size: ");
	civ3_base::string!(pub str_free_size = b"Free size: ");
	civ3_base::string!(pub str_heap_notice = b"Heap Notice!!");
	civ3_base::string!(pub str_heap_shortage = b"Aborting due to a heap shortage!");
	civ3_base::string!(pub str_out_of_heap = b"out of heap space in new function");
	civ3_base::string!(pub str_requested_size = b"Requested size: ");
}

/// exit's code when the heap runs out.
const out_of_heap: u32 = 3;

/// Shows `message` and ends the process, as both allocation failures do.
fn abort_with(message: &[u8], caption: &[u8]) -> ! {
	dialog::message(message, caption, Buttons::Ok, Icon::Information);
	exit(out_of_heap)
}

/// operator new's failure, where the arena could not take the object: "out
/// of heap space in new function".
fn new_failed() -> ! {
	abort_with(
		source_literals::str_out_of_heap.get(),
		source_literals::str_aborting.get(),
	)
}

/// The label's fixed-width copy (`bytes` of it, its NUL among them),
/// followed by the value as _itoa writes it.
fn append_number(text: &mut [u8], label: &[u8], bytes: u32, value: u32) {
	let end = cstr::len(text);
	let mut copy = label.to_vec();
	copy.resize(bytes as usize, 0);
	text[end..end + bytes as usize].copy_from_slice(&copy);
	let mut digits = [0u8; 12];
	write_decimal(&mut digits, value as i32);
	cstr::append(text, &digits);
}

/// The arena's message before it ends the process: what it has and what
/// was asked of it, built with the temporary string's functions, which the
/// compiler inlined. The original builds it in the game's temporary string,
/// which nothing reads before the process ends: here a buffer of its size.
fn heap_shortage(arena: &Arena, size: u32) -> ! {
	// "Heap shortage..." is copied as 33 bytes, the labels as 12 and
	// "Requested size: " as 17, with their NULs.
	const shortage_bytes: usize = 33;
	const label_bytes: u32 = 12;
	const requested_bytes: u32 = 17;
	let mut text = [0u8; 0x1000];
	let shortage = source_literals::str_heap_shortage.get();
	text[..shortage.len()].copy_from_slice(shortage);
	text[shortage.len()..shortage_bytes].fill(0);
	append_newline(&mut text);
	append_number(
		&mut text,
		source_literals::str_base_size.get(),
		label_bytes,
		arena.size as u32,
	);
	append_newline(&mut text);
	append_number(
		&mut text,
		source_literals::str_free_size.get(),
		label_bytes,
		arena.free as u32,
	);
	append_newline(&mut text);
	append_number(
		&mut text,
		source_literals::str_requested_size.get(),
		requested_bytes,
		size,
	);
	abort_with(cstr::view(&text), source_literals::str_heap_notice.get())
}

impl Arena {
	/// Arena::alloc(size): the next `size` bytes of the arena. One that is
	/// short grows by 0x400 bytes at a time until they fit, but for a fixed
	/// one, which returns none; a growth that fails ends the process.
	///
	/// The original keeps `next` where it was when realloc moves the buffer,
	/// so that the blocks it gave, and the next one, point into freed memory
	/// A block here is an offset into the buffer,
	/// which follows it as realloc leaves it when it grows in place.
	pub fn alloc(&mut self, size: i32) -> Option<ArenaAt> {
		while self.free < size {
			if self.flags & Arena::fixed != 0 {
				return None;
			}
			let grown_size = (self.size + Arena::growth) as u32 as usize;
			let buffer = self.buffer.get_or_insert_with(Vec::new);
			let short = buffer
				.try_reserve_exact(grown_size.saturating_sub(buffer.len()))
				.is_err();
			if short {
				heap_shortage(self, size as u32);
			}
			if let Some(buffer) = self.buffer.as_mut() {
				buffer.resize(grown_size, 0);
			}
			self.size += Arena::growth;
			self.free += Arena::growth;
		}
		// An arena that was never sized has no `next`: the original's null,
		// whose block its callers then fail on.
		let block = self.next;
		self.next = block.map(|at| ArenaAt(at.0 + size as u32));
		self.free -= size;
		block
	}
}

/// operator new(size, arena) (arena_new), which many callers inline: the
/// block of an object in `arena`, or the heap's for none; an arena that
/// cannot take it ends the process ("out of heap space in new function").
/// It leaves the arena in `object_arena`, for the constructor to keep in
/// the object, or none for the heap's block. The original's malloc that
/// fails has no counterpart: a Rust allocation that fails ends the process.
pub fn new_in_arena(es: &mut EngineState, size: u32, arena: Option<ArenaRef>) -> Option<Block> {
	if let Some(arena) = arena {
		let Some(at) = es.arenas[arena].alloc(size as i32) else {
			new_failed()
		};
		es.object_arena = Some(arena);
		return Some(Block::Arena { arena, at });
	}
	es.object_arena = None;
	Some(Block::Heap)
}

/// `new_in_arena` as the engine's own callers reach it.
pub fn arena_new(es: &mut EngineState, size: u32, arena: Option<ArenaRef>) -> Option<Block> {
	new_in_arena(es, size, arena)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn alloc_grows_by_0x400() {
		let mut arena = Arena::new();
		arena.resize(0x10);
		assert_eq!(arena.alloc(8), Some(ArenaAt(0)));
		assert_eq!(arena.alloc(0x20), Some(ArenaAt(8)));
		assert_eq!((arena.size, arena.free), (0x410, 0x410 - 0x28));
		assert_eq!(arena.buffer.as_ref().map(Vec::len), Some(0x410));
		arena.flags = Arena::fixed;
		assert_eq!(arena.alloc(0x400), None);
		assert_eq!(arena.alloc(0x10), Some(ArenaAt(0x28)));
	}

	#[test]
	fn new_in_arena_keeps_the_arena() {
		let mut es = EngineState::new();
		let mut made = Arena::new();
		made.resize(0x40);
		let arena = es.arenas.insert(made);
		assert_eq!(
			new_in_arena(&mut es, 0x10, Some(arena)),
			Some(Block::Arena {
				arena,
				at: ArenaAt(0)
			})
		);
		assert_eq!(es.object_arena, Some(arena));
		assert_eq!(new_in_arena(&mut es, 0x10, None), Some(Block::Heap));
		assert_eq!(es.object_arena, None);
	}
}
