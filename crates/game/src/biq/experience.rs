//! The scenario's EXPR records, the units' experience levels: Conscript,
//! Regular, Veteran and Elite. Their reader (reader.rs) and write
//! (writer.rs).

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct ExperienceLevel {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04
	pub name: FixedString<32>,
	/// 0x24, 1 from the constructor
	pub base_hit_points: i32,
	/// 0x28, a percentage
	pub retreat_bonus: i32,
}

impl ExperienceLevel {
	pub const TAG: u32 = fourcc(b"EXPR");

	/// The name, then the numbers as one group.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		reader.field_of(&mut self.name);
		let _ =
			reader.field_of(&mut self.base_hit_points) && reader.field_of(&mut self.retreat_bonus);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.name);
		writer.one_field(&self.base_hit_points);
		writer.one_field(&self.retreat_bonus);
		writer.finish();
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<ExperienceLevel>(
			0x2c,
			&[
				("unread", 0x00),
				("name", 0x04),
				("base_hit_points", 0x24),
				("retreat_bonus", 0x28),
			],
		);
	}
}
