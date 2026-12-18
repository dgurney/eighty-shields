//! The scenario's resources, its GOOD section: one record per resource,
//! whose fields are the file's from the record's length on. A tile's
//! resource is its index in the scenario's array. Their constructor, the
//! scenario's resize of their array, their reader and their write. The
//! loader reads the GOOD section itself, with this reader for each record,
//! and the writer writes it with the write.

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc, original_offset};

use crate::biq::reader::RecordReader;
use crate::biq::records::resize_records;
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;

const STR_GOOD_NAME: &[u8] = b"Good Name";

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Resource {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04
	pub name: FixedString<24>,
	/// 0x1c
	pub civilopedia_entry: FixedString<32>,
	/// 0x3c, Resource::bonus, luxury or strategic
	pub r#type: i32,
	/// 0x40
	pub appearance_ratio: i32,
	/// 0x44
	pub disappearance_probability: i32,
	/// 0x48
	pub icon: i32,
	/// 0x4c, a TECH record's index, or -1
	pub required_tech: i32,
	/// 0x50
	pub food: i32,
	/// 0x54
	pub shields: i32,
	/// 0x58
	pub commerce: i32,
}

impl Resource {
	pub const TAG: u32 = fourcc(b"GOOD");

	// Resource::Type
	pub const BONUS: i32 = 0;
	pub const LUXURY: i32 = 1;
	pub const STRATEGIC: i32 = 2;

	/// The default name and an empty entry, no tech, the rest 0.
	pub fn new() -> Self {
		Self {
			name: FixedString::from_text(STR_GOOD_NAME),
			required_tech: -1,
			..Self::default()
		}
	}

	/// read(stream): the record from its length on.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		reader.field_of(&mut self.name);
		reader.field_of(&mut self.civilopedia_entry);
		let _ = reader.field_of(&mut self.r#type)
			&& reader.field_of(&mut self.appearance_ratio)
			&& reader.field_of(&mut self.disappearance_probability)
			&& reader.field_of(&mut self.icon)
			&& reader.field_of(&mut self.required_tech);
		// The yields as one read.
		reader.span(&mut *self, original_offset!(Resource, "food"), 0xc);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order, the yields as one as it reads them.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.name);
		writer.one_field(&self.civilopedia_entry);
		writer.one_field(&self.r#type);
		writer.one_field(&self.appearance_ratio);
		writer.one_field(&self.disappearance_probability);
		writer.one_field(&self.icon);
		writer.one_field(&self.required_tech);
		writer.span(self, original_offset!(Resource, "food"), 0xc);
		writer.finish();
	}

	/// Its type: a luxury or a strategic resource is one that trades, a
	/// bonus one does not.
	pub fn is_tradable(&self) -> bool {
		self.r#type == Self::LUXURY || self.r#type == Self::STRATEGIC
	}

	pub fn is_luxury(&self) -> bool {
		self.r#type == Self::LUXURY
	}

	pub fn is_strategic(&self) -> bool {
		self.r#type == Self::STRATEGIC
	}
}

impl Scenario {
	/// resize(count): the array freed as one block, without destructors,
	/// and a new one of `count` constructed records (none for 0 or less, or
	/// if the allocation fails). The count is set whatever happens.
	pub fn resources_resize(&mut self, count: i32) {
		resize_records(
			&mut self.resources,
			&mut self.resource_count,
			count,
			Resource::new,
		);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Resource>(
			0x5c,
			&[
				("unread", 0x00),
				("name", 0x04),
				("civilopedia_entry", 0x1c),
				("type", 0x3c),
				("appearance_ratio", 0x40),
				("disappearance_probability", 0x44),
				("icon", 0x48),
				("required_tech", 0x4c),
				("food", 0x50),
				("shields", 0x54),
				("commerce", 0x58),
			],
		);
	}
}
