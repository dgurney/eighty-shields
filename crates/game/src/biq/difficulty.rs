//! The scenario's DIFF records, the difficulty levels, as their reader
//! (reader.rs) reads them from the file, and their write (writer.rs). The
//! section's reader is in sections.rs.

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Difficulty {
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

impl Difficulty {
	pub const tag: u32 = fourcc(b"DIFF");

	/// The name, then the rest as one group. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.name);
		let _ = r.field_of(&mut self.content_citizens)
			&& r.field_of(&mut self.max_government_transition)
			&& r.field_of(&mut self.ai_defensive_start_units)
			&& r.field_of(&mut self.ai_offensive_start_units)
			&& r.field_of(&mut self.extra_start_unit_1)
			&& r.field_of(&mut self.extra_start_unit_2)
			&& r.field_of(&mut self.additional_free_support)
			&& r.field_of(&mut self.bonus_per_city)
			&& r.field_of(&mut self.barbarian_attack_bonus)
			&& r.field_of(&mut self.cost_factor)
			&& r.field_of(&mut self.optimal_cities_percent)
			&& r.field_of(&mut self.ai_trade_rate)
			&& r.field_of(&mut self.corruption_percent)
			&& r.field_of(&mut self.quelled_citizens);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.name);
		w.one_field(&self.content_citizens);
		w.one_field(&self.max_government_transition);
		w.one_field(&self.ai_defensive_start_units);
		w.one_field(&self.ai_offensive_start_units);
		w.one_field(&self.extra_start_unit_1);
		w.one_field(&self.extra_start_unit_2);
		w.one_field(&self.additional_free_support);
		w.one_field(&self.bonus_per_city);
		w.one_field(&self.barbarian_attack_bonus);
		w.one_field(&self.cost_factor);
		w.one_field(&self.optimal_cities_percent);
		w.one_field(&self.ai_trade_rate);
		w.one_field(&self.corruption_percent);
		w.one_field(&self.quelled_citizens);
		w.finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Difficulty>(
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
