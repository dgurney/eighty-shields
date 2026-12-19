//! Transfers named fields at their offsets in the save format. DataIO reads
//! the shared prefix of two blocks, which can end inside a scalar.

use civ3_base::layout::{self, SaveBytes, SavedRange, write_block};
use civ3_base::raw::store;

use crate::engine::dataio::{BlockOwner, DataIOBase};

/// A record's payload that a transfer writes (zeroed first) or reads, a
/// field at a time at its offset in the file; a field the payload ends in
/// moves as far as the payload has it.
pub struct SavedFields<'a> {
	payload: &'a mut [u8],
	size: u32,
	writing: bool,
}

impl<'a> SavedFields<'a> {
	pub fn new(payload: &'a mut [u8], size: u32, writing: bool) -> Self {
		if writing {
			payload[..size as usize].fill(0);
		}
		Self {
			payload,
			size,
			writing,
		}
	}

	/// An integer, a flag or a float at `offset`: its bytes, as many as the
	/// payload has; a read of part of it keeps the field's other bytes.
	pub fn scalar<T: SaveBytes>(&mut self, offset: u32, field: &mut T) {
		if offset >= self.size {
			return;
		}
		let count = T::LAYOUT.size.min(self.size - offset);
		let bytes = &mut self.payload[offset as usize..(offset + count) as usize];
		if self.writing {
			field.save_bytes(0, count, bytes);
		} else {
			field.load_bytes(0, count, bytes);
		}
	}

	/// An original address or handle kept for compatibility in the file.
	pub fn saved_word(&mut self, offset: u32, value: u32) {
		if self.writing && offset < self.size {
			let count = 4.min(self.size - offset) as usize;
			self.payload[offset as usize..offset as usize + count]
				.copy_from_slice(&value.to_le_bytes()[..count]);
		}
	}

	/// A word which belongs only to the file, such as a timer vtable from
	/// the release which wrote a saved game.
	pub fn file_word(&mut self, offset: u32, value: &mut u32) {
		if offset >= self.size {
			return;
		}
		if self.writing {
			self.saved_word(offset, *value);
		} else {
			let count = 4.min(self.size - offset) as usize;
			let mut bytes = value.to_le_bytes();
			bytes[..count].copy_from_slice(&self.payload[offset as usize..offset as usize + count]);
			*value = u32::from_le_bytes(bytes);
		}
	}

	/// A mixed-kind slot whose value in this record is a packed tile: its
	/// word's integer, moved as `file_word` moves one.
	pub fn word(&mut self, offset: u32, field: &mut u32) {
		self.file_word(offset, field);
	}
}

/// A record of `range` of `object` (which `owner` names) written at
/// `record`: the base's block set to the range, the header, and the range's
/// fields in file order, gaps zeroed. The bytes with the header.
pub fn write_saved_record<V: layout::SavedFields + ?Sized>(
	io: &mut DataIOBase,
	owner: BlockOwner,
	object: &V,
	range: &SavedRange,
	record: &mut [u8],
) -> u32 {
	write_saved_record_in(io, owner, 0, object, range, record)
}

/// `write_saved_record` of an object at original offset `at` of `owner`
/// (a member's record, as the game's date).
#[inline(always)]
pub fn write_saved_record_in<V: layout::SavedFields + ?Sized>(
	io: &mut DataIOBase,
	owner: BlockOwner,
	at: u32,
	object: &V,
	range: &SavedRange,
	record: &mut [u8],
) -> u32 {
	io.set_block_in(owner, at, range);
	store(record, 0, io.fourcc);
	store(record, 4, range.size() as i32);
	let header = DataIOBase::HEADER as usize;
	write_block(
		object,
		range,
		&mut record[header..header + range.size() as usize],
	);
	DataIOBase::HEADER as u32 + range.size()
}

/// A record of `range` of `object` read from `record`: the base's block set
/// to the range, then as much of the range as the record has. The record's
/// bytes with the header, or 0 for another FOURCC.
pub fn read_saved_record<V: layout::SavedFields + ?Sized>(
	io: &mut DataIOBase,
	owner: BlockOwner,
	object: &mut V,
	range: &SavedRange,
	record: &[u8],
) -> u32 {
	read_saved_record_in(io, owner, 0, object, range, record)
}

/// `read_saved_record` of an object at original offset `at` of `owner`.
pub fn read_saved_record_in<V: layout::SavedFields + ?Sized>(
	io: &mut DataIOBase,
	owner: BlockOwner,
	at: u32,
	object: &mut V,
	range: &SavedRange,
	record: &[u8],
) -> u32 {
	io.set_block_in(owner, at, range);
	let Some(recorded) = io.payload_size(record) else {
		return 0;
	};
	let count = recorded.min(range.size());
	let Some(payload) = io.payload(record, count) else {
		return 0;
	};
	crate::engine::dataio::copy_saved(object, range, payload, count);
	recorded.wrapping_add(DataIOBase::HEADER as u32)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn partial_fields() {
		let mut payload = [0xffu8; 6];
		let mut fields = SavedFields::new(&mut payload, 6, true);
		fields.scalar(0, &mut 0x1122_3344u32);
		fields.scalar(4, &mut 0x5566_7788u32);
		assert_eq!(payload, [0x44, 0x33, 0x22, 0x11, 0x88, 0x77]);
		let mut fields = SavedFields::new(&mut payload, 6, false);
		let mut value = 0xaabb_ccddu32;
		fields.scalar(4, &mut value);
		assert_eq!(value, 0xaabb_7788);
		let mut word = 0u32;
		fields.file_word(2, &mut word);
		assert_eq!(word, 0x7788_1122);
	}
}
