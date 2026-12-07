//! The scenario's WSIZ records, the world sizes from Tiny to Huge: their
//! reader (reader.rs) and write (writer.rs).

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct WorldSize {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04, 16 from the constructor
	pub optimal_cities: i32,
	/// 0x08, 1000 from the constructor
	pub tech_rate: i32,
	/// 0x0c, one field of the reader's; the constructor leaves it
	pub unknown_0c: [u8; 24],
	/// 0x24
	pub name: FixedString<32>,
	/// 0x44, 100 from the constructor
	pub height: i32,
	/// 0x48, 1 from the constructor
	pub civ_distance: i32,
	/// 0x4c, 8 from the constructor
	pub civ_count: i32,
	/// 0x50, 100 from the constructor
	pub width: i32,
}

impl WorldSize {
	pub const TAG: u32 = fourcc(b"WSIZ");

	/// The count the loader expects, which it only reports an error for.
	pub const EXPECTED_COUNT: i32 = 5;

	/// The cities and the tech rate as one group, the unknown bytes and the
	/// name alone, then the map's numbers as one group. Returns fseek's
	/// result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		let _ = r.field_of(&mut self.optimal_cities) && r.field_of(&mut self.tech_rate);
		r.field_of(&mut self.unknown_0c);
		r.field_of(&mut self.name);
		let _ = r.field_of(&mut self.height)
			&& r.field_of(&mut self.civ_distance)
			&& r.field_of(&mut self.civ_count)
			&& r.field_of(&mut self.width);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.optimal_cities);
		w.one_field(&self.tech_rate);
		w.one_field(&self.unknown_0c);
		w.one_field(&self.name);
		w.one_field(&self.height);
		w.one_field(&self.civ_distance);
		w.one_field(&self.civ_count);
		w.one_field(&self.width);
		w.finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<WorldSize>(
			0x54,
			&[
				("unread", 0x00),
				("optimal_cities", 0x04),
				("tech_rate", 0x08),
				("unknown_0c", 0x0c),
				("name", 0x24),
				("height", 0x44),
				("civ_distance", 0x48),
				("civ_count", 0x4c),
				("width", 0x50),
			],
		);
	}
}
