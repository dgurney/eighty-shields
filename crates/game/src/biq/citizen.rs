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
pub struct Citizen {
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

impl Citizen {
	pub const TAG: u32 = fourcc(b"CTZN");

	/// Not the default, no names, no tech, no effects.
	pub fn new() -> Self {
		let mut z = Self::default();
		z.unread = 0;
		z.is_default = 0;
		z.name.assign_padded(b"");
		z.civilopedia.assign_padded(b"");
		z.plural.assign_padded(b"");
		z.luxury = 0;
		z.research = 0;
		z.tax = 0;
		z.required_tech = -1;
		z.corruption = 0;
		z.construction = 0;
		z
	}

	/// read(file): the record, and the rest skipped. Returns fseek's
	/// result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.is_default);
		let _ = r.field_of(&mut self.name)
			&& r.field_of(&mut self.civilopedia)
			&& r.field_of(&mut self.plural);
		r.field_of(&mut self.required_tech);
		r.span(&mut *self, original_offset!(Citizen, "luxury"), 0xc);
		let _ = r.field_of(&mut self.corruption) && r.field_of(&mut self.construction);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order, the rates as one as it reads them. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let z = &*self;
		let mut w = RecordWriter::new(file);
		w.one_field(&z.is_default);
		w.one_field(&z.name);
		w.one_field(&z.civilopedia);
		w.one_field(&z.plural);
		w.one_field(&z.required_tech);
		w.span(z, original_offset!(Citizen, "luxury"), 0xc);
		w.one_field(&z.corruption);
		w.one_field(&z.construction);
		w.finish()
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
			Citizen::new,
		);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Citizen>(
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
