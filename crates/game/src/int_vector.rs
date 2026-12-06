//! MSVC 6's `std::vector<int>` layout from the original binary for vectors
//! whose storage the value hash sees (`biq::IntVector`): its size, checked
//! subscript, insert, resize, assignment and erase, the copies and fills they
//! use, and the range error that every vector's check throws.
//!
//! The vector keeps its block, whose length is the room from `first` to
//! `end`, and its size, from `first` to `last`, as element counts; a vector
//! without a block (a null `first`) has neither. Its growth is the
//! original's: a block that is too small is replaced by one of twice the
//! vector's size, or what it needs if that is more.

use civ3_base::diagnostics::{DiagnosticSite, uncaught_throw_at};
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, string};

/// The most bytes the heap gives a block.
const most_heap_bytes: u32 = 0xffff_ffe0;

/// MSVC 6's `std::vector<int>` (`crate::biq::unit_type`'s IntVector, 0x10
/// bytes).
#[derive(Clone, Debug, Default, PartialEq, Eq, Fields)]
pub struct IntVector {
	/// 0x00, an empty class's byte that nothing reads, 0 where the original
	/// copies a byte of its frame that nothing set.
	#[hash(skip)]
	pub allocator: u8,
	/// 0x04, the block from `first` to `end`, or none.
	#[hash(custom)]
	pub first: Option<Vec<i32>>,
	/// 0x08, `last` as the elements from `first`.
	#[hash(skip)]
	pub last: u32,
	/// 0x0c, `end` as the elements from `first`: the block's length.
	#[hash(skip)]
	pub end: u32,
}

// first..last owns the elements; end is reserved capacity. The allocator
// is copied from the stack where the vector is made: not the game's.
impl Visit for IntVector {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.vector("items", self.items_or_none());
	}
}

impl IntVector {
	/// Empty (its constructor, which the original inlines).
	pub fn new() -> Self {
		Self::default()
	}

	/// The elements, or none without a block.
	pub fn items_or_none(&self) -> Option<&[i32]> {
		self.first
			.as_ref()
			.map(|block| &block[..self.last as usize])
	}
	/// The elements.
	pub fn items(&self) -> &[i32] {
		self.items_or_none().unwrap_or(&[])
	}
	pub fn items_mut(&mut self) -> &mut [i32] {
		let last = self.last as usize;
		match self.first.as_mut() {
			Some(block) => &mut block[..last],
			None => &mut [],
		}
	}

	/// Its block freed and the vector emptied (its destructor, which the
	/// original inlines).
	pub fn destruct(&mut self) {
		self.first = None;
		self.last = 0;
		self.end = 0;
	}

	/// The elements from first to last.
	pub fn size(&self) -> u32 {
		if self.first.is_some() { self.last } else { 0 }
	}

	/// resize(n, value): elements of `value` added up to `n`, in new storage
	/// where it has no room (twice its size, or what it needs if that is
	/// more), or the vector cut to `n` (int_vector_resize).
	pub fn resize(&mut self, n: u32, value: i32) {
		let size = self.size();
		if size >= n {
			if self.first.is_some() && n < size {
				self.last = n;
			}
			return;
		}
		let more = n - size;
		if self.end - self.last < more {
			let grow = if self.first.is_some() && self.last > more {
				self.last
			} else {
				more
			};
			let capacity = (self.size() + grow) as i32;
			let mut block = vec![0; capacity.max(0) as usize];
			let kept = self.items().len();
			block[..kept].copy_from_slice(self.items());
			block[kept..kept + more as usize].fill(value);
			self.end = capacity as u32;
			self.last = (kept as u32) + more;
			self.first = Some(block);
			return;
		}
		if more == 0 {
			return;
		}
		let last = self.last as usize;
		let block = self.first.as_mut().expect("a vector with room has a block");
		block[last..last + more as usize].fill(value);
		self.last += more;
	}

	/// The same resize, through the entries' instantiation.
	pub fn resize_entry(&mut self, n: u32, value: i32) {
		self.resize(n, value);
	}

	/// erase(from, to): [to, last) moved down to `from`, the end with it;
	/// `from`.
	pub fn erase(&mut self, from: u32, to: u32) -> u32 {
		let last = self.last;
		if let Some(block) = self.first.as_mut() {
			block.copy_within(to as usize..last as usize, from as usize);
		}
		self.last = from + (last - to);
		from
	}

	/// insert(at, n, value): `n` copies of `value` at `at`, the elements
	/// after it moved up, in new storage where it has no room (twice its
	/// size, or what it needs if that is more).
	pub fn insert(&mut self, at: u32, n: u32, value: i32) {
		if n <= self.end - self.last {
			if n == 0 {
				return;
			}
			let (at, last, n) = (at as usize, self.last as usize, n as usize);
			let block = self.first.as_mut().expect("a vector with room has a block");
			block.copy_within(at..last, at + n);
			block[at..at + n].fill(value);
			self.last += n as u32;
			return;
		}
		let size = self.size();
		let grow = if self.first.is_some() && size > n {
			size
		} else {
			n
		};
		// A block whose ints pass the heap's 0xffffffe0 bytes, which only
		// an edited file's count asks for, the heap does not give: the
		// vector stays as it was, where the original's operator new gives
		// null that the fill writes through.
		if (u64::from(size) + u64::from(grow)) * 4 > u64::from(most_heap_bytes) {
			return;
		}
		let capacity = (size + grow) as i32;
		let mut block = vec![0; capacity.max(0) as usize];
		let items = self.items();
		let at = at as usize;
		block[..at].copy_from_slice(&items[..at]);
		block[at..at + n as usize].fill(value);
		block[at + n as usize..items.len() + n as usize].copy_from_slice(&items[at..]);
		self.last = size + n;
		self.end = capacity as u32;
		self.first = Some(block);
	}

	/// operator=: the other vector's elements, over this one's where it has
	/// as many or room for them, else in new storage of their count. `self`.
	pub fn assign(&mut self, other: &IntVector) -> &mut IntVector {
		let want = other.size();
		if want <= self.size() || (self.first.is_some() && want <= self.end) {
			if let Some(block) = self.first.as_mut() {
				block[..want as usize].copy_from_slice(other.items());
			}
			// The end is the other's count past this block's start, or the
			// start for a vector without a block.
			self.last = if other.first.is_some() { want } else { 0 };
			return self;
		}
		self.first = Some(other.items().to_vec());
		self.last = want;
		self.end = want;
		self
	}
}

/// The plain copy (std::copy), which writes every place: the end of the
/// copy.
pub fn copy(from: &[i32], to: &mut [i32]) -> usize {
	to[..from.len()].copy_from_slice(from);
	from.len()
}

/// The checked subscript: the element `i`, after the range error for one
/// past the end.
pub fn int_vector_at(v: &mut IntVector, i: u32) -> &mut i32 {
	if v.first.is_none() || v.size() <= i {
		vector_out_of_range();
	}
	&mut v.items_mut()[i as usize]
}

// The vectors' range error (MSVC 6's _Xran): an out_of_range of "invalid
// vector<T> subscript" thrown, which the game never catches. `thrown` is the
// original's call of _CxxThrowException (0x0064aa07): the vectors'
// (0x00576da0), the lava's (0x004f73b0) and the military advisor's unit
// rows' (0x005772a0), whose copies of it differ only in their unwind tables.
string!(str_invalid_vector_subscript = b"invalid vector<T> subscript");

fn throw_out_of_range(thrown: DiagnosticSite) -> ! {
	uncaught_throw_at(
		thrown,
		"std::out_of_range",
		str_invalid_vector_subscript.get(),
	)
}

pub fn vector_out_of_range() -> ! {
	throw_out_of_range(DiagnosticSite::vector_subscript_throw)
}
pub fn lava_out_of_range() -> ! {
	throw_out_of_range(DiagnosticSite::lava_subscript_throw)
}
pub fn unit_rows_out_of_range() -> ! {
	throw_out_of_range(DiagnosticSite::unit_row_subscript_throw)
}

#[cfg(test)]
mod tests;
