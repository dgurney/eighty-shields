//! A scenario's CTZN record, a kind of citizen: its fields as in the BIQ
//! file, from the length on. Its constructor, reader and write, and the
//! array's resize; the section's reader is inline in the scenario's loader,
//! its writer in the scenario's writer.

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc, original_offset};

use crate::biq::reader::RecordReader;
use crate::biq::records::resize_records;
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct CitizenType {
	/// 0x00, the record's length, then what is left of it
	pub unread: u32,
	/// 0x04, the scenario's default_citizen is the last with it set
	pub is_default: i32,
	/// 0x08
	pub name: FixedString<32>,
	/// 0x28
	pub civilopedia: FixedString<32>,
	/// 0x48
	pub plural: FixedString<32>,
	/// 0x68, or -1
	pub required_tech: i32,
	/// 0x6c, read with research and tax as one field
	pub luxury: i32,
	/// 0x70
	pub research: i32,
	/// 0x74
	pub tax: i32,
	/// 0x78
	pub corruption: i32,
	/// 0x7c
	pub construction: i32,
}

impl CitizenType {
	pub const TAG: u32 = fourcc(b"CTZN");

	/// Not the default, no names, no tech, no effects.
	pub fn new() -> Self {
		Self {
			required_tech: -1,
			..Self::default()
		}
	}

	/// read(file): the record, and the rest skipped.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		reader.field_of(&mut self.is_default);
		let _ = reader.field_of(&mut self.name)
			&& reader.field_of(&mut self.civilopedia)
			&& reader.field_of(&mut self.plural);
		reader.field_of(&mut self.required_tech);
		reader.span(&mut *self, original_offset!(CitizenType, "luxury"), 0xc);
		let _ = reader.field_of(&mut self.corruption) && reader.field_of(&mut self.construction);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order, the rates as one as it reads them.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.is_default);
		writer.one_field(&self.name);
		writer.one_field(&self.civilopedia);
		writer.one_field(&self.plural);
		writer.one_field(&self.required_tech);
		writer.span(self, original_offset!(CitizenType, "luxury"), 0xc);
		writer.one_field(&self.corruption);
		writer.one_field(&self.construction);
		writer.finish();
	}
}

impl Scenario {
	/// resize(count): the array freed and a new one of `count` records,
	/// each constructed; none for a count of 0 or less, or if the
	/// allocation fails. The count is stored anyway.
	pub fn resize_citizens(&mut self, count: i32) {
		resize_records(
			&mut self.citizens,
			&mut self.citizen_count,
			count,
			CitizenType::new,
		);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<CitizenType>(
			0x80,
			&[
				("unread", 0x00),
				("is_default", 0x04),
				("name", 0x08),
				("civilopedia", 0x28),
				("plural", 0x48),
				("required_tech", 0x68),
				("luxury", 0x6c),
				("research", 0x70),
				("tax", 0x74),
				("corruption", 0x78),
				("construction", 0x7c),
			],
		);
	}
}
