//! The scenario's ESPN records, the diplomats' and spies' missions: their
//! reader (reader.rs) and write (writer.rs).

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct EspionageMission {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04, the prompt: "Choose the civilization for your embassy"
	pub description: FixedString<128>,
	/// 0x84
	pub name: FixedString<64>,
	/// 0xc4
	pub civilopedia_entry: FixedString<32>,
	/// 0xe4, bits: 1 diplomats, 2 spies (an agent's kind, espionage_can_run)
	pub performed_by: i32,
	/// 0xe8
	pub base_cost: i32,
}

impl EspionageMission {
	pub const TAG: u32 = fourcc(b"ESPN");

	/// The count the loader expects, which it only reports an error for,
	/// and the records whose base_cost it sets for a file before 2.10.
	pub const EXPECTED_COUNT: i32 = 9;

	/// The texts alone, then the numbers as one group.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		reader.field_of(&mut self.description);
		reader.field_of(&mut self.name);
		reader.field_of(&mut self.civilopedia_entry);
		let _ = reader.field_of(&mut self.performed_by) && reader.field_of(&mut self.base_cost);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.description);
		writer.one_field(&self.name);
		writer.one_field(&self.civilopedia_entry);
		writer.one_field(&self.performed_by);
		writer.one_field(&self.base_cost);
		writer.finish();
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<EspionageMission>(
			0xec,
			&[
				("unread", 0x00),
				("description", 0x04),
				("name", 0x84),
				("civilopedia_entry", 0xc4),
				("performed_by", 0xe4),
				("base_cost", 0xe8),
			],
		);
	}
}
