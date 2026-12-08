//! What the scenario's record readers share: a record is its length and
//! that many bytes, of which the reader reads a field only while what is
//! left of the length holds it, and seeks past the rest at the end. The
//! originals read each field with `fread(field, 1, size, f)` and subtract
//! what fread returns, so a file that ends early leaves the rest of the
//! length to the seek.
//!
//! The readers keep what is left in the record (its `unread`) or in a
//! local; the reader here keeps it, and a reader whose record keeps it
//! starts from the record's and stores `left()` back. A group of fields
//! stops at the first that does not fit, as the original's checks jump past
//! the rest of the group.
//!
//! A read of several fields as one (the original's `fread` of the bytes from
//! one field to the end of another) is `span`, which reads the record's
//! bytes at their original offsets; an array that the record allocates is
//! read as one with `items`. A file that ends inside such a read fills as
//! many bytes of the fields as it has, in order.

use civ3_base::FixedString;
use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::{fread, fseek};
use civ3_base::layout::SaveBytes;

pub struct RecordReader<'f> {
	f: &'f mut CrtFile,
	left: u32,
}

impl<'f> RecordReader<'f> {
	const SEEK_CUR: i32 = 1;

	/// A reader whose count of what is left starts at `left` (the record's
	/// `unread`, or a local's 0).
	pub fn new(file: &'f mut CrtFile, left: u32) -> Self {
		Self { f: file, left }
	}

	pub fn left(&self) -> u32 {
		self.left
	}

	/// The record's length, read over what is left; a file that ends first
	/// leaves it as it was.
	pub fn read_length(&mut self) {
		let mut bytes = self.left.to_le_bytes();
		fread(&mut bytes, 4, 1, self.f);
		self.left = u32::from_le_bytes(bytes);
	}

	/// `at` read whole where what is left holds it.
	pub fn field(&mut self, at: &mut [u8]) -> bool {
		if self.left < at.len() as u32 {
			return false;
		}
		self.read(at);
		true
	}

	/// A field of the record's: an integer, a float, a text, or an array of
	/// them, where what is left holds it.
	pub fn field_of<T: SaveBytes>(&mut self, field: &mut T) -> bool {
		if self.left < T::LAYOUT.size {
			return false;
		}
		self.read_of(field);
		true
	}

	/// A field read, as much as the file has, whatever is left.
	pub fn read_of<T: SaveBytes>(&mut self, field: &mut T) {
		let size = T::LAYOUT.size;
		let mut bytes = vec![0; size as usize];
		let n = fread(&mut bytes, 1, size, self.f);
		field.load_bytes(0, n, &bytes[..n as usize]);
		self.left -= n;
	}

	/// A text field, its bytes whole.
	pub fn text<const N: usize>(&mut self, field: &mut FixedString<N>) -> bool {
		self.field(&mut field.chars)
	}

	/// Fields read as one: the `size` bytes of `record` from its original
	/// offset `at`, where what is left holds them.
	pub fn span<V: SaveBytes>(&mut self, record: &mut V, at: u32, size: u32) -> bool {
		if self.left < size {
			return false;
		}
		self.read_span(record, at, size);
		true
	}

	/// The same read whatever is left.
	pub fn read_span<V: SaveBytes>(&mut self, record: &mut V, at: u32, size: u32) {
		let mut bytes = vec![0; size as usize];
		let n = fread(&mut bytes, 1, size, self.f);
		record.load_bytes(at, at + n, &bytes[..n as usize]);
		self.left -= n;
	}

	/// An array that the record allocates, read as one where what is left
	/// holds all of it.
	pub fn items<T: SaveBytes>(&mut self, items: &mut [T]) -> bool {
		if self.left < items_size::<T>(items.len()) {
			return false;
		}
		self.read_items(items);
		true
	}

	/// The same read whatever is left.
	pub fn read_items<T: SaveBytes>(&mut self, items: &mut [T]) {
		let size = items_size::<T>(items.len());
		let mut bytes = vec![0; size as usize];
		let n = fread(&mut bytes, 1, size, self.f);
		let item = T::LAYOUT.size as usize;
		for (value, chunk) in items.iter_mut().zip(bytes[..n as usize].chunks(item)) {
			value.load_bytes(0, chunk.len() as u32, chunk);
		}
		self.left -= n;
	}

	/// `at` read, as much as the file has, whatever is left.
	pub fn read(&mut self, at: &mut [u8]) {
		let n = fread(at, 1, at.len() as u32, self.f);
		self.left -= n;
	}

	/// Each of `fields` while what is left holds it.
	pub fn group(&mut self, fields: &mut [&mut [u8]]) -> bool {
		for at in fields.iter_mut() {
			if !self.field(at) {
				return false;
			}
		}
		true
	}

	/// The seek past what is left: fseek's result.
	pub fn finish(&mut self) -> i32 {
		fseek(self.f, self.left as i32, Self::SEEK_CUR)
	}
}

/// A dword read with `fread(&x, 4, 1, file)` into a local of 0: a file that
/// ends inside it leaves the bytes it lacks 0.
pub fn read_dword(file: &mut CrtFile) -> u32 {
	let mut bytes = [0u8; 4];
	fread(&mut bytes, 4, 1, file);
	u32::from_le_bytes(bytes)
}

/// A section's tag and count, each a dword read into a local of 0. Returns
/// the count.
pub fn read_header(file: &mut CrtFile) -> u32 {
	read_dword(file);
	read_dword(file)
}

/// The bytes of `count` items, as the original's `count * size` (wrapping
/// at 32 bits).
pub fn items_size<T: SaveBytes>(count: usize) -> u32 {
	(count as u32).wrapping_mul(T::LAYOUT.size)
}
