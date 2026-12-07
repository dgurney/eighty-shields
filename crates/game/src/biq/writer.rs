//! What the scenario's record writes share, the inverse of a reader
//! (reader.rs): a record is its length, then its fields, `fwrite(field, 1,
//! size, f)` each. The originals note `ftell`, write the length as 0, then
//! the fields, note `ftell` again, seek back to write the length at its
//! place and seek on to where they were. The length is the sum of what
//! those fwrites gave, so a stream that takes fewer bytes than it is given
//! gets a length that counts only what it took, whatever the two ftells
//! say.
//!
//! Fields written as one (`span`) are the record's bytes at their original
//! offsets; an array that the record allocates is written as one with
//! `items`.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::{fseek, ftell, fwrite};
use civ3_base::layout::SaveBytes;

pub struct RecordWriter<'f> {
	f: &'f mut CrtFile,
	start: i32,
	written: u32,
}

impl<'f> RecordWriter<'f> {
	const SEEK_SET: i32 = 0;

	/// The writer at the file's place, with the length's 0 written there.
	pub fn new(f: &'f mut CrtFile) -> Self {
		let start = ftell(f);
		fwrite(&0u32.to_le_bytes(), 4, 1, f);
		Self {
			f,
			start,
			written: 0,
		}
	}

	pub fn field(&mut self, at: &[u8]) {
		self.written += fwrite(at, 1, at.len() as u32, self.f);
	}

	/// A field of the record's, its bytes as the original's memory holds it.
	pub fn one_field<T: SaveBytes>(&mut self, field: &T) {
		let mut bytes = vec![0; T::LAYOUT.size as usize];
		field.save_bytes(0, T::LAYOUT.size, &mut bytes);
		self.field(&bytes);
	}

	/// Fields written as one: the `size` bytes of `record` from its original
	/// offset `at`.
	pub fn span<V: SaveBytes>(&mut self, record: &V, at: u32, size: u32) {
		let mut bytes = vec![0; size as usize];
		record.save_bytes(at, at + size, &mut bytes);
		self.field(&bytes);
	}

	/// An array that the record allocates, written as one.
	pub fn items<T: SaveBytes>(&mut self, items: &[T]) {
		let item = T::LAYOUT.size as usize;
		let mut bytes = vec![0; items.len() * item];
		for (k, chunk) in bytes.chunks_mut(item).enumerate() {
			items[k].save_bytes(0, item as u32, chunk);
		}
		self.field(&bytes);
	}

	pub fn written(&self) -> u32 {
		self.written
	}

	/// The length written at its place, and the file back at its end:
	/// fseek's result.
	pub fn finish(&mut self) -> i32 {
		let end = ftell(self.f);
		fseek(self.f, self.start, Self::SEEK_SET);
		fwrite(&self.written.to_le_bytes(), 4, 1, self.f);
		fseek(self.f, end, Self::SEEK_SET)
	}
}
