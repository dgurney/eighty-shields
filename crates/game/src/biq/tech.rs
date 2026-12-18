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

const STR_TECH_NAME: &[u8] = b"Tech Name";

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
	pub const TAG: u32 = fourcc(b"TECH");

	/// Both `City::diseaseCheck` and `City::plagueCheck` call `Leader::has_tech(8)`.
	/// This is a fixed technology index (Writing in the standard rules).
	pub const DISEASE_PROTECTION_INDEX: i32 = 8;

	// These are bits of `Tech::flags`. Scenarios can assign them to any advance.
	pub const ENABLES_DIPLOMATS: u32 = 1 << 0;
	pub const IRRIGATION_ANYWHERE: u32 = 1 << 1;
	pub const BRIDGES: u32 = 1 << 2;
	pub const SEA_TRADE: u32 = 1 << 13;
	pub const OCEAN_TRADE: u32 = 1 << 14;
	pub const DOUBLE_WORK_RATE: u32 = 1 << 18;
	pub const FREE_ADVANCE: u32 = 1 << 21;
	pub const REVEAL_MAP: u32 = 1 << 22;

	/// A format of 0 kept the flavours in bits 10 to 16; the reader moves
	/// them to 0 to 6 and sets this one.
	pub const CURRENT_FORMAT: i32 = 1;
	pub const OLD_FLAVOURS: u32 = 0x1fc00;

	/// The constructor, which the resize runs for each record of a new
	/// array: the name "Tech Name", no key, no era and no prerequisites. The
	/// icon, flavours and format are left as the zeroed heap has them.
	pub fn new() -> Self {
		Self {
			name: FixedString::from_text(STR_TECH_NAME),
			era: -1,
			prerequisites: [-1; 4],
			..Self::default()
		}
	}

	/// read(file): the record, a format of 0 converted (its flavours were in
	/// bits 10 to 16), and the rest skipped. Flavours that are not read are
	/// 0, and so is a format.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		let _ = reader.field_of(&mut self.name) && reader.field_of(&mut self.civilopedia);
		let _ = reader.field_of(&mut self.cost)
			&& reader.field_of(&mut self.era)
			&& reader.field_of(&mut self.icon)
			&& reader.field_of(&mut self.x)
			&& reader.field_of(&mut self.y);
		reader.field_of(&mut self.prerequisites);
		if !(reader.field_of(&mut self.flags) && reader.field_of(&mut self.flavours)) {
			self.flavours = 0;
		}
		if !reader.field_of(&mut self.format) {
			self.format = 0;
		}
		if self.format == 0 {
			let old = self.flavours & Self::OLD_FLAVOURS;
			if old != 0 {
				self.flavours = old >> 10;
			}
			self.format = Self::CURRENT_FORMAT;
		}
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.name);
		writer.one_field(&self.civilopedia);
		writer.one_field(&self.cost);
		writer.one_field(&self.era);
		writer.one_field(&self.icon);
		writer.one_field(&self.x);
		writer.one_field(&self.y);
		writer.one_field(&self.prerequisites);
		writer.one_field(&self.flags);
		writer.one_field(&self.flavours);
		writer.one_field(&self.format);
		writer.finish();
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
