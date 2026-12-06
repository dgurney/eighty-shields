//! The scenario's CULT records, the opinions a culture has of a stronger
//! one, from "in awe of" to "disdainful of": their reader and write, and the
//! scenario's search for the lowest of their ratios, which the loader makes
//! after reading them.

use civ3_base::crt::CrtFile;
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::writer::RecordWriter;
use crate::scenario::Scenario;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Culture {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04
	pub name: FixedString<64>,
	/// 0x44
	pub propaganda_chance: i32,
	/// 0x48, ratio_numerator * 100 / ratio_denominator in the files seen
	pub ratio_percent: i32,
	/// 0x4c, 1 from the constructor
	pub ratio_denominator: i32,
	/// 0x50, 1 from the constructor
	pub ratio_numerator: i32,
	/// 0x54
	pub initial_resistance_chance: i32,
	/// 0x58
	pub continued_resistance_chance: i32,
}

impl Culture {
	pub const tag: u32 = fourcc(b"CULT");

	/// The record reader (reader.rs): the name, then the rest as one group.
	/// Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.name);
		let _ = r.field_of(&mut self.propaganda_chance)
			&& r.field_of(&mut self.ratio_percent)
			&& r.field_of(&mut self.ratio_denominator)
			&& r.field_of(&mut self.ratio_numerator)
			&& r.field_of(&mut self.initial_resistance_chance)
			&& r.field_of(&mut self.continued_resistance_chance);
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.name);
		w.one_field(&self.propaganda_chance);
		w.one_field(&self.ratio_percent);
		w.one_field(&self.ratio_denominator);
		w.one_field(&self.ratio_numerator);
		w.one_field(&self.initial_resistance_chance);
		w.one_field(&self.continued_resistance_chance);
		w.finish()
	}
}

impl Scenario {
	/// find_lowest_culture_ratio(): the first record of the lowest
	/// ratio_percent (signed), and its index, unless the loader's -1 is an
	/// index already and none is lower.
	pub fn find_lowest_culture_ratio(&mut self) {
		let n = self.culture_count;
		for i in 0..n {
			// The records of the count, as far as the array has them: the
			// resize stores a count it makes no array for where the
			// allocation fails.
			let Some(ratio) = self
				.cultures
				.as_ref()
				.and_then(|records| records.get(i as usize))
				.map(|r| r.ratio_percent)
			else {
				break;
			};
			if self.lowest_culture_ratio_index == -1 || ratio < self.lowest_culture_ratio {
				self.lowest_culture_ratio_index = i;
				self.lowest_culture_ratio = ratio;
			}
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Culture>(
			0x5c,
			&[
				("unread", 0x00),
				("name", 0x04),
				("propaganda_chance", 0x44),
				("ratio_percent", 0x48),
				("ratio_denominator", 0x4c),
				("ratio_numerator", 0x50),
				("initial_resistance_chance", 0x54),
				("continued_resistance_chance", 0x58),
			],
		);
	}

	#[test]
	fn lowest_ratio() {
		let mut s = Scenario::default();
		s.resize_cultures(3);
		let ratios = [100, 50, 50];
		for (r, ratio) in s.cultures.as_mut().unwrap().iter_mut().zip(ratios) {
			r.ratio_percent = ratio;
		}
		s.lowest_culture_ratio = 0;
		s.lowest_culture_ratio_index = -1;
		s.find_lowest_culture_ratio();
		assert_eq!(
			(s.lowest_culture_ratio, s.lowest_culture_ratio_index),
			(50, 1)
		);
	}
}
