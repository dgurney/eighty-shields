use std::collections::BTreeMap;
use std::ptr::{self, NonNull};

struct Block {
	pointer: NonNull<u8>,
	bytes: usize,
}

// SAFETY: bookkeeping owns the allocation; C++ accesses its payload through
// raw pointers. The global heap lock serializes changes to every extent.
unsafe impl Send for Block {}

impl Block {
	fn allocate(bytes: usize) -> Option<Self> {
		if bytes > isize::MAX as usize {
			return None;
		}
		// SAFETY: calloc owns a distinct allocation even when the game requests zero bytes.
		let pointer = NonNull::new(unsafe { libc::calloc(1, bytes.max(1)) }.cast())?;
		mark_new_bytes(pointer.as_ptr(), bytes);
		Some(Self { pointer, bytes })
	}

	fn grow_or_shrink(&mut self, bytes: usize) -> bool {
		// SAFETY: this block owns the allocation, and bytes is nonzero and in range.
		let Some(pointer) = NonNull::new(
			unsafe { libc::realloc(self.pointer.as_ptr().cast(), bytes) }.cast::<u8>(),
		) else {
			return false;
		};
		if bytes > self.bytes {
			// SAFETY: realloc preserved the prefix and reserved space for the tail.
			let tail = unsafe { pointer.as_ptr().add(self.bytes) };
			unsafe { tail.write_bytes(0, bytes - self.bytes) };
			mark_new_bytes(tail, bytes - self.bytes);
		}
		self.pointer = pointer;
		self.bytes = bytes;
		true
	}
}

impl Drop for Block {
	fn drop(&mut self) {
		// SAFETY: Block uniquely owns the allocation returned by calloc or realloc.
		unsafe { libc::free(self.pointer.as_ptr().cast()) }
	}
}

fn mark_new_bytes(pointer: *mut u8, bytes: usize) {
	#[cfg(feature = "bridge")]
	{
		// SAFETY: the allocator reserved the entire range being marked.
		unsafe { crate::bridge::ffi::mark_new_heap_bytes(pointer, bytes) };
	}
	#[cfg(not(feature = "bridge"))]
	let _ = (pointer, bytes);
}

#[derive(Default)]
pub(crate) struct Heap {
	blocks: BTreeMap<usize, Block>,
}

impl Heap {
	pub(crate) fn allocate(&mut self, bytes: usize) -> *mut u8 {
		let Some(block) = Block::allocate(bytes) else {
			return ptr::null_mut();
		};
		let pointer = block.pointer.as_ptr();
		self.blocks.insert(pointer.addr(), block);
		pointer
	}

	pub(crate) fn release(&mut self, address: usize) {
		if address != 0 && self.blocks.remove(&address).is_none() {
			crate::log::fatal(format_args!(
				"cannot free untracked game heap address {address:#x}"
			));
		}
	}

	pub(crate) fn reallocate(&mut self, address: usize, bytes: usize) -> *mut u8 {
		if address == 0 {
			return self.allocate(bytes);
		}
		if bytes == 0 {
			self.release(address);
			return ptr::null_mut();
		}
		if bytes > isize::MAX as usize {
			return ptr::null_mut();
		}
		let Some(mut block) = self.blocks.remove(&address) else {
			return ptr::null_mut();
		};
		let result = if block.grow_or_shrink(bytes) {
			block.pointer.as_ptr()
		} else {
			ptr::null_mut()
		};
		self.blocks.insert(block.pointer.as_ptr().addr(), block);
		result
	}

	pub(crate) fn size(&self, address: usize) -> usize {
		self.blocks[&address].bytes
	}

	pub(crate) fn available(&self, address: usize) -> usize {
		self.blocks
			.range(..=address)
			.next_back()
			.map_or(0, |(&start, block)| {
				block.bytes.saturating_sub(address - start)
			})
	}

	pub(crate) fn extents(&self) -> impl Iterator<Item = (*const u8, usize)> + '_ {
		self.blocks
			.values()
			.map(|block| (block.pointer.as_ptr().cast_const(), block.bytes))
	}

	pub(crate) fn usage(&self) -> (usize, usize) {
		(
			self.blocks.len(),
			self.blocks.values().map(|block| block.bytes).sum(),
		)
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn tracks_requested_extents_through_resize_and_release() {
		let mut heap = Heap::default();
		let block = heap.allocate(32);
		let empty = heap.allocate(0);
		assert!(!block.is_null() && !empty.is_null());
		assert_eq!(heap.usage(), (2, 32));
		assert_eq!(heap.size(empty.addr()), 0);
		assert_eq!(heap.available(block.addr() + 1), 31);
		assert_eq!(heap.available(block.addr() + 32), 0);
		assert!(heap.reallocate(block.addr(), usize::MAX).is_null());
		assert_eq!(heap.size(block.addr()), 32);
		let grown = heap.reallocate(block.addr(), 64);
		assert!(!grown.is_null());
		assert_eq!(heap.size(grown.addr()), 64);
		assert_eq!(heap.available(grown.addr() + 63), 1);
		assert!(
			heap.extents()
				.any(|extent| extent == (grown.cast_const(), 64))
		);
		assert!(heap.reallocate(grown.addr(), 0).is_null());
		heap.release(empty.addr());
		assert_eq!(heap.usage(), (0, 0));
	}
}
