//! The scenario's DIFF records, the difficulty levels, as their reader
//! (reader.rs) reads them from the file, and their write (writer.rs). The
//! section's reader is in sections.rs.

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct DifficultyLevel {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04
	pub name: FixedString<64>,
	/// 0x44
	pub content_citizens: i32,
	/// 0x48
	pub max_government_transition: i32,
	/// 0x4c
	pub ai_defensive_start_units: i32,
	/// 0x50
	pub ai_offensive_start_units: i32,
	/// 0x54
	pub extra_start_unit_1: i32,
	/// 0x58
	pub extra_start_unit_2: i32,
	/// 0x5c
	pub additional_free_support: i32,
	/// 0x60
	pub bonus_per_city: i32,
	/// 0x64
	pub barbarian_attack_bonus: i32,
	/// 0x68, 1 from the constructor
	pub cost_factor: i32,
	/// 0x6c, 100 from the constructor
	pub optimal_cities_percent: i32,
	/// 0x70, 100 from the constructor
	pub ai_trade_rate: i32,
	/// 0x74, 100 from the constructor
	pub corruption_percent: i32,
	/// 0x78, 1 from the constructor
	pub quelled_citizens: i32,
}

impl DifficultyLevel {
	pub const TAG: u32 = fourcc(b"DIFF");

	/// The name, then the rest as one group.
	pub fn read(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		reader.field_of(&mut self.name);
		let _ = reader.field_of(&mut self.content_citizens)
			&& reader.field_of(&mut self.max_government_transition)
			&& reader.field_of(&mut self.ai_defensive_start_units)
			&& reader.field_of(&mut self.ai_offensive_start_units)
			&& reader.field_of(&mut self.extra_start_unit_1)
			&& reader.field_of(&mut self.extra_start_unit_2)
			&& reader.field_of(&mut self.additional_free_support)
			&& reader.field_of(&mut self.bonus_per_city)
			&& reader.field_of(&mut self.barbarian_attack_bonus)
			&& reader.field_of(&mut self.cost_factor)
			&& reader.field_of(&mut self.optimal_cities_percent)
			&& reader.field_of(&mut self.ai_trade_rate)
			&& reader.field_of(&mut self.corruption_percent)
			&& reader.field_of(&mut self.quelled_citizens);
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.name);
		writer.one_field(&self.content_citizens);
		writer.one_field(&self.max_government_transition);
		writer.one_field(&self.ai_defensive_start_units);
		writer.one_field(&self.ai_offensive_start_units);
		writer.one_field(&self.extra_start_unit_1);
		writer.one_field(&self.extra_start_unit_2);
		writer.one_field(&self.additional_free_support);
		writer.one_field(&self.bonus_per_city);
		writer.one_field(&self.barbarian_attack_bonus);
		writer.one_field(&self.cost_factor);
		writer.one_field(&self.optimal_cities_percent);
		writer.one_field(&self.ai_trade_rate);
		writer.one_field(&self.corruption_percent);
		writer.one_field(&self.quelled_citizens);
		writer.finish();
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<DifficultyLevel>(
			0x7c,
			&[
				("unread", 0x00),
				("name", 0x04),
				("content_citizens", 0x44),
				("max_government_transition", 0x48),
				("ai_defensive_start_units", 0x4c),
				("ai_offensive_start_units", 0x50),
				("extra_start_unit_1", 0x54),
				("extra_start_unit_2", 0x58),
				("additional_free_support", 0x5c),
				("bonus_per_city", 0x60),
				("barbarian_attack_bonus", 0x64),
				("cost_factor", 0x68),
				("optimal_cities_percent", 0x6c),
				("ai_trade_rate", 0x70),
				("corruption_percent", 0x74),
				("quelled_citizens", 0x78),
			],
		);
	}
}
