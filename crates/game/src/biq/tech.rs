//! A scenario's TECH record, a tech: its fields as in the BIQ file, from
//! the length on. The scenario's techs, its TECH section: a record's init,
//! reader and write, and the array's resize. The section's reader is inline
//! in the scenario's loader.

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::records::resize_records;
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;

civ3_base::string!(str_tech_name = b"Tech Name");

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Tech {
	/// 0x00, the record's length, then what is left of it
	pub unread: u32,
	/// 0x04
	pub name: FixedString<32>,
	/// 0x24, TECH_Bronze_Working
	pub civilopedia: FixedString<32>,
	/// 0x44
	pub cost: i32,
	/// 0x48, or -1, which the loader does not count
	pub era: i32,
	/// 0x4c [guess: the BIQ's advance icon]; the init leaves it
	pub icon: i32,
	/// 0x50, in the tech tree
	pub x: i32,
	/// 0x54
	pub y: i32,
	/// 0x58, techs, or -1; read as one field
	pub prerequisites: [i32; 4],
	/// 0x68
	pub flags: u32,
	/// 0x6c, a bit per flavour
	pub flavours: u32,
	/// 0x70, the record's: 0 is converted to 1
	pub format: i32,
}

impl Tech {
	pub const tag: u32 = fourcc(b"TECH");

	/// A format of 0 kept the flavours in bits 10 to 16; the reader moves
	/// them to 0 to 6 and sets this one.
	pub const current_format: i32 = 1;
	pub const old_flavours: u32 = 0x1fc00;

	/// The constructor, which the resize runs for each record of a new
	/// array: the name "Tech Name", no key, no era and no prerequisites. The
	/// icon, flavours and format are left as the zeroed heap has them.
	pub fn new() -> Self {
		let mut t = Self::default();
		t.unread = 0;
		t.name.assign_padded(str_tech_name.get());
		t.civilopedia.assign_padded(b"");
		t.cost = 0;
		t.era = -1;
		t.x = 0;
		t.y = 0;
		t.flags = 0;
		t.prerequisites = [-1; 4];
		t
	}

	/// read(file): the record, a format of 0 converted (its flavours were in
	/// bits 10 to 16), and the rest skipped. Flavours that are not read are
	/// 0, and so is a format. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		let _ = r.field_of(&mut self.name) && r.field_of(&mut self.civilopedia);
		let _ = r.field_of(&mut self.cost)
			&& r.field_of(&mut self.era)
			&& r.field_of(&mut self.icon)
			&& r.field_of(&mut self.x)
			&& r.field_of(&mut self.y);
		r.field_of(&mut self.prerequisites);
		if !(r.field_of(&mut self.flags) && r.field_of(&mut self.flavours)) {
			self.flavours = 0;
		}
		if !r.field_of(&mut self.format) {
			self.format = 0;
		}
		if self.format == 0 {
			let old = self.flavours;
			if old & Self::old_flavours != 0 {
				self.flavours = 0;
				for bit in 10..=16u32 {
					if old & 1 << bit != 0 {
						self.flavours |= 1 << (bit - 10);
					}
				}
			}
			self.format = Self::current_format;
		}
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let t = &*self;
		let mut w = RecordWriter::new(file);
		w.one_field(&t.name);
		w.one_field(&t.civilopedia);
		w.one_field(&t.cost);
		w.one_field(&t.era);
		w.one_field(&t.icon);
		w.one_field(&t.x);
		w.one_field(&t.y);
		w.one_field(&t.prerequisites);
		w.one_field(&t.flags);
		w.one_field(&t.flavours);
		w.one_field(&t.format);
		w.finish()
	}
}

impl Scenario {
	/// resize(count): the array freed and a new one of `count` records,
	/// each init'ed; none for a count of 0 or less, or if the allocation
	/// fails. The count is stored anyway.
	pub fn resize_techs(&mut self, count: i32) {
		resize_records(&mut self.techs, &mut self.tech_count, count, Tech::new);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Tech>(
			0x74,
			&[
				("unread", 0x00),
				("name", 0x04),
				("civilopedia", 0x24),
				("cost", 0x44),
				("era", 0x48),
				("icon", 0x4c),
				("x", 0x50),
				("y", 0x54),
				("prerequisites", 0x58),
				("flags", 0x68),
				("flavours", 0x6c),
				("format", 0x70),
			],
		);
	}
}
