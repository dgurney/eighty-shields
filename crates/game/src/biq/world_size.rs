//! The scenario's WSIZ records, world size presets: their
//! reader (reader.rs) and write (writer.rs).

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct WorldSize {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04, 16 from the constructor
	pub optimal_cities: i32,
	/// 0x08, 1000 from the constructor
	pub tech_rate: i32,
	/// 0x0c, reserved bytes carried through WSIZ as a single field.
	pub reserved: [u8; 24],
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

	pub const LEGACY_COUNT: i32 = 5;
	pub const BIQ_VERSION: (u32, u32) = (13, 1);

	pub fn new() -> Self {
		Self {
			optimal_cities: 16,
			tech_rate: 1000,
			height: 100,
			civ_distance: 1,
			civ_count: 8,
			width: 100,
			..Self::default()
		}
	}

	// Preferences and multiplayer choices reserve 5 for Random. Map and
	// rules records always use the dense WSIZ index instead.
	pub const RANDOM: i32 = Self::LEGACY_COUNT;

	pub fn choice(index: i32) -> i32 {
		index + i32::from(index >= Self::RANDOM)
	}

	pub fn index(choice: i32) -> Option<i32> {
		(choice != Self::RANDOM).then(|| choice - i32::from(choice > Self::RANDOM))
	}

	/// The cities and the tech rate as one group, the reserved bytes and the
	/// name alone, then the map's numbers as one group.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		let _ = reader.field_of(&mut self.optimal_cities) && reader.field_of(&mut self.tech_rate);
		reader.field_of(&mut self.reserved);
		reader.field_of(&mut self.name);
		let _ = reader.field_of(&mut self.height)
			&& reader.field_of(&mut self.civ_distance)
			&& reader.field_of(&mut self.civ_count)
			&& reader.field_of(&mut self.width);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.optimal_cities);
		writer.one_field(&self.tech_rate);
		writer.one_field(&self.reserved);
		writer.one_field(&self.name);
		writer.one_field(&self.height);
		writer.one_field(&self.civ_distance);
		writer.one_field(&self.civ_count);
		writer.one_field(&self.width);
		writer.finish();
	}
}

impl Scenario {
	pub fn size_choices(&self) -> i32 {
		if self.version.major == 13 {
			self.world_size_count
		} else {
			WorldSize::LEGACY_COUNT
		}
	}

	/// Only the active preset affects a running game. Fit it into the
	/// original five slots before the first save so WRLD and the embedded
	/// rules agree even in a reader that only understands Conquests.
	pub fn keep_played_size(&mut self) {
		let count = WorldSize::LEGACY_COUNT;
		if self.size_choices() <= count {
			return;
		}
		let index = &mut self.map.world.world_size;
		let sizes = self.world_sizes.as_mut().unwrap();
		if *index >= count {
			sizes.swap((count - 1) as usize, *index as usize);
			*index = count - 1;
		}
		sizes.truncate(count as usize);
		self.world_size_count = count;
		if (self.version.major, self.version.minor) == WorldSize::BIQ_VERSION {
			(self.version.major, self.version.minor) = (12, 8);
		}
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
				("reserved", 0x0c),
				("name", 0x24),
				("height", 0x44),
				("civ_distance", 0x48),
				("civ_count", 0x4c),
				("width", 0x50),
			],
		);
	}
}
