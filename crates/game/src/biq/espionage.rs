//! The scenario's ESPN records, the diplomats' and spies' missions: their
//! reader (reader.rs) and write (writer.rs).

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Espionage {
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

impl Espionage {
	pub const tag: u32 = fourcc(b"ESPN");

	/// The count the loader expects, which it only reports an error for,
	/// and the records whose base_cost it sets for a file before 2.10.
	pub const expected_count: i32 = 9;

	/// The texts alone, then the numbers as one group. Returns fseek's
	/// result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.description);
		r.field_of(&mut self.name);
		r.field_of(&mut self.civilopedia_entry);
		let _ = r.field_of(&mut self.performed_by) && r.field_of(&mut self.base_cost);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.description);
		w.one_field(&self.name);
		w.one_field(&self.civilopedia_entry);
		w.one_field(&self.performed_by);
		w.one_field(&self.base_cost);
		w.finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Espionage>(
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
