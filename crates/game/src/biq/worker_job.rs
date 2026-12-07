//! The scenario's TFRM records, the workers' jobs: mines, roads, airfields
//! and the others. Their constructor, reader and write.

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct WorkerJob {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04
	pub name: FixedString<32>,
	/// 0x24
	pub civilopedia_entry: FixedString<32>,
	/// 0x44, 1 from the constructor
	pub turns: i32,
	/// 0x48, a TECH index or -1
	pub required_tech: i32,
	/// 0x4c, GOOD indices or -1, one field of the reader's
	pub required_resources: [i32; 2],
	/// 0x54
	pub order: FixedString<32>,
}

impl WorkerJob {
	pub const TAG: u32 = fourcc(b"TFRM");

	/// The jobs the loader allocates, whatever the file's count: more than
	/// that only reports an error, and the original's reader reads them past
	/// the array.
	pub const COUNT: i32 = 13;
	/// The jobs of a file before 11.15 whose three the loader adds.
	pub const COUNT_BEFORE_11_15: i32 = 10;

	// WorkerJob::Job
	pub const MINE: i32 = 0;
	pub const IRRIGATION: i32 = 1;
	pub const FORTRESS: i32 = 2;
	pub const ROAD: i32 = 3;
	pub const RAILROAD: i32 = 4;
	pub const PLANT_FOREST: i32 = 5;
	pub const CLEAR_FOREST: i32 = 6;
	pub const CLEAR_WETLANDS: i32 = 7;
	pub const CLEAR_DAMAGE: i32 = 8;
	pub const AIRFIELD: i32 = 9;
	pub const RADAR_TOWER: i32 = 10;
	pub const OUTPOST: i32 = 11;
	pub const BARRICADE: i32 = 12;

	/// No names, one turn, nothing required.
	pub fn new() -> Self {
		let mut r = Self::default();
		r.unread = 0;
		r.name.assign_padded(b"");
		r.civilopedia_entry.assign_padded(b"");
		r.turns = 1;
		r.required_tech = -1;
		r.required_resources = [-1; 2];
		r.order.assign_padded(b"");
		r
	}

	/// The record reader (reader.rs): the name and the entry as one group,
	/// the turns and the tech as another, then the resources and the order.
	/// Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		let _ = r.field_of(&mut self.name) && r.field_of(&mut self.civilopedia_entry);
		let _ = r.field_of(&mut self.turns) && r.field_of(&mut self.required_tech);
		r.field_of(&mut self.required_resources);
		r.field_of(&mut self.order);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.name);
		w.one_field(&self.civilopedia_entry);
		w.one_field(&self.turns);
		w.one_field(&self.required_tech);
		w.one_field(&self.required_resources);
		w.one_field(&self.order);
		w.finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<WorkerJob>(
			0x74,
			&[
				("unread", 0x00),
				("name", 0x04),
				("civilopedia_entry", 0x24),
				("turns", 0x44),
				("required_tech", 0x48),
				("required_resources", 0x4c),
				("order", 0x54),
			],
		);
	}
}
