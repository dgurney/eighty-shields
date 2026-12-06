//! The scenario's EXPR records, the units' experience levels: Conscript,
//! Regular, Veteran and Elite. Their reader (reader.rs) and write
//! (writer.rs).

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Experience {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04
	pub name: FixedString<32>,
	/// 0x24, 1 from the constructor
	pub base_hit_points: i32,
	/// 0x28, a percentage
	pub retreat_bonus: i32,
}

impl Experience {
	pub const tag: u32 = fourcc(b"EXPR");

	/// The name, then the numbers as one group. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.name);
		let _ = r.field_of(&mut self.base_hit_points) && r.field_of(&mut self.retreat_bonus);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.name);
		w.one_field(&self.base_hit_points);
		w.one_field(&self.retreat_bonus);
		w.finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Experience>(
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
