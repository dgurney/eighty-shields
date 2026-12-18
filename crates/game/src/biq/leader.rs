//! The scenario's LEAD records, its players as the scenario sets them up.
//! The game's players are another structure (`crate::player::Leader`),
//! which the scenario's start from. Their constructor, reset, reader,
//! write and the setters of their starting units' and techs' counts.

use civ3_base::crt::CrtFile;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, fourcc};

use crate::biq::reader::RecordReader;
use crate::biq::records::new_block;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;

/// A kind of unit a player starts with, and how many.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct StartUnit {
	/// 0x0, 1 from the setter
	pub count: i32,
	/// 0x4, a PRTO index, -1 from the setter
	pub unit_type: i32,
}

/// The arrays are their counts', allocated by the setters (or the reader's
/// copies of them), and freed with the record. Reset leaves `unread`.
#[derive(Fields, Clone, Default, PartialEq)]
#[layout(size = 0x6c)]
pub struct LeaderInfo {
	/// 0x00, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x04
	pub custom_civ_data: i32,
	/// 0x08, reset's argument
	pub human: i32,
	/// 0x0c, one field of the reader's; reset clears 40 bytes
	pub name: FixedString<40>,
	/// 0x34, new StartUnit[start_unit_count]
	#[hash(custom)]
	pub start_units: Option<Vec<StartUnit>>,
	/// 0x38
	pub gender: i32,
	/// 0x3c, TECH indices: new int[start_tech_count], -1 at first
	#[hash(custom)]
	pub start_techs: Option<Vec<i32>>,
	/// 0x40, a DIFF index, or -2 [guess: the game's]
	pub difficulty: i32,
	/// 0x44
	pub initial_era: i32,
	/// 0x48
	pub start_cash: i32,
	/// 0x4c, a GOVT index or -1
	pub government: i32,
	/// 0x50
	pub start_tech_count: i32,
	/// 0x54
	pub start_unit_count: i32,
	/// 0x58, a RACE index, or -3 from reset
	pub civ: i32,
	/// 0x5c
	pub color: i32,
	/// 0x60, 0 where the record ends before it or any field from difficulty on
	pub skip_first_turn: i32,
	/// 0x64, 1 from reset, 0 before the reader reads it; below 1, difficulty 6 is -2
	pub record_version: i32,
	/// 0x68, 0 where the record ends before it
	pub start_embassies: u8,
}

/// The starting units and techs after the record's other fields, as many as
/// their counts.
impl Visit for LeaderInfo {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"start_units",
			self.start_units.as_deref(),
			i64::from(self.start_unit_count),
		);
		h.array(
			"start_techs",
			self.start_techs.as_deref(),
			i64::from(self.start_tech_count),
		);
	}
}

impl LeaderInfo {
	pub const TAG: u32 = fourcc(b"LEAD");

	/// Reset's difficulty and civ, and the difficulty of a record whose
	/// record_version is below 1 that the reader turns into the first.
	pub const DEFAULT_DIFFICULTY: i32 = -2;
	pub const DEFAULT_CIV: i32 = -3;
	pub const OLD_DEFAULT_DIFFICULTY: i32 = 6;

	/// A start unit as the setters make it: one unit of no type.
	const NO_START_UNIT: StartUnit = StartUnit {
		count: 1,
		unit_type: -1,
	};

	/// The constructor: no arrays, then the reset of a computer player's.
	pub fn new() -> Self {
		let mut r = Self::default();
		r.reset(0);
		r
	}

	/// reset(human): nothing set up but whether it is human, the arrays
	/// freed.
	pub fn reset(&mut self, human: u32) {
		self.custom_civ_data = 0;
		self.human = human as i32;
		self.name.assign_padded(b"");
		self.gender = 0;
		self.difficulty = Self::DEFAULT_DIFFICULTY;
		self.initial_era = 0;
		self.start_cash = 0;
		self.government = -1;
		self.start_techs = None;
		self.start_tech_count = 0;
		self.start_units = None;
		self.start_unit_count = 0;
		self.civ = Self::DEFAULT_CIV;
		self.color = 0;
		self.skip_first_turn = 0;
		self.start_embassies = 0;
		self.record_version = 1;
	}

	/// set_start_tech_count(n): the techs freed, and n allocated, each -1.
	pub fn set_start_tech_count(&mut self, n: u32) {
		self.start_techs = None;
		self.start_tech_count = n as i32;
		if n != 0 {
			self.start_techs = new_block(n, -1);
		}
	}

	/// set_start_unit_count(n): the units freed, and n kinds allocated, each
	/// one unit of no type.
	pub fn set_start_unit_count(&mut self, n: u32) {
		self.start_units = None;
		self.start_unit_count = n as i32;
		if n != 0 {
			self.start_units = new_block(n, Self::NO_START_UNIT);
		}
	}

	/// assign(other): its fields copied from other's but record_version (the
	/// name at most 39 characters, NUL-ended; the start cash clamped to 0
	/// to 1000000 and the colour to 0 to 32, as clamp_int and the setters
	/// do) and its arrays made anew of other's counts, as the setters make
	/// them: the units' counts clamped to 1 to 25. Where an array the count
	/// asks for is not there (its allocation failed), its entries are
	/// skipped rather than read or written through null.
	pub fn assign(&mut self, leader: &LeaderInfo) {
		self.unread = leader.unread;
		self.custom_civ_data = leader.custom_civ_data;
		self.human = leader.human;
		self.name.assign_padded(leader.name.view());
		self.set_start_unit_count(leader.start_unit_count as u32);
		let units = self.start_unit_count.max(0) as usize;
		if let (Some(to), Some(from)) = (self.start_units.as_mut(), leader.start_units.as_deref()) {
			for (to, from) in to.iter_mut().zip(from).take(units) {
				to.count = clamp_int(from.count, 1, 25);
				to.unit_type = from.unit_type;
			}
		}
		self.gender = leader.gender;
		self.set_start_tech_count(leader.start_tech_count as u32);
		let techs = self.start_tech_count.max(0) as usize;
		if let (Some(to), Some(from)) = (self.start_techs.as_mut(), leader.start_techs.as_deref()) {
			for (to, &from) in to.iter_mut().zip(from).take(techs) {
				*to = from;
			}
		}
		self.difficulty = leader.difficulty;
		self.initial_era = leader.initial_era;
		self.start_cash = clamp_int(leader.start_cash, 0, 1_000_000);
		self.government = leader.government;
		self.civ = leader.civ;
		self.color = leader.color.clamp(0, 32);
		self.skip_first_turn = leader.skip_first_turn;
		self.start_embassies = leader.start_embassies;
	}

	/// The reader (reader.rs): the arrays of starting units and techs
	/// reallocated from their counts in the file as the setters do, the
	/// group from the difficulty to skip_first_turn, which clears the latter
	/// if it stops early, and start_embassies, cleared where the record ends
	/// before it. A record whose record_version is below 1, as the reader clears
	/// it before reading, gets the default difficulty for 6.
	pub fn read(&mut self, file: &mut CrtFile) {
		self.record_version = 0;
		let mut reader = RecordReader::new(file, self.unread);
		reader.read_length();
		let _ = reader.field_of(&mut self.custom_civ_data) && reader.field_of(&mut self.human);
		reader.field_of(&mut self.name);
		// A count read, and its array reallocated by its setter.
		if reader.left() >= 4 {
			reader.field_of(&mut self.start_unit_count);
			self.set_start_unit_count(self.start_unit_count as u32);
		}
		if self.start_unit_count != 0
			&& let Some(units) = self.start_units.as_mut()
		{
			reader.items(&mut units[..]);
		}
		if reader.field_of(&mut self.gender) && reader.left() >= 4 {
			reader.field_of(&mut self.start_tech_count);
			self.set_start_tech_count(self.start_tech_count as u32);
		}
		if self.start_tech_count != 0
			&& let Some(techs) = self.start_techs.as_mut()
		{
			reader.items(&mut techs[..]);
		}
		if !(reader.field_of(&mut self.difficulty)
			&& reader.field_of(&mut self.initial_era)
			&& reader.field_of(&mut self.start_cash)
			&& reader.field_of(&mut self.government)
			&& reader.field_of(&mut self.civ)
			&& reader.field_of(&mut self.color)
			&& reader.field_of(&mut self.skip_first_turn))
		{
			self.skip_first_turn = 0;
		}
		reader.field_of(&mut self.record_version);
		if !reader.field_of(&mut self.start_embassies) {
			self.start_embassies = 0;
		}
		if self.record_version < 1 && self.difficulty == Self::OLD_DEFAULT_DIFFICULTY {
			self.difficulty = Self::DEFAULT_DIFFICULTY;
		}
		self.unread = reader.left();
		reader.finish();
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order, each array as one after its count where the record has both a
	/// count that is not 0 and the array, whatever the count. unread is not
	/// written.
	pub fn write(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.custom_civ_data);
		writer.one_field(&self.human);
		writer.one_field(&self.name);
		writer.one_field(&self.start_unit_count);
		let n = self.start_unit_count as u32;
		if n != 0
			&& let Some(units) = self.start_units.as_deref()
		{
			// The count's units, as far as the array has them.
			writer.items(&units[..(n as usize).min(units.len())]);
		}
		writer.one_field(&self.gender);
		writer.one_field(&self.start_tech_count);
		let n = self.start_tech_count as u32;
		if n != 0
			&& let Some(techs) = self.start_techs.as_deref()
		{
			writer.items(&techs[..(n as usize).min(techs.len())]);
		}
		writer.one_field(&self.difficulty);
		writer.one_field(&self.initial_era);
		writer.one_field(&self.start_cash);
		writer.one_field(&self.government);
		writer.one_field(&self.civ);
		writer.one_field(&self.color);
		writer.one_field(&self.skip_first_turn);
		writer.one_field(&self.record_version);
		writer.one_field(&self.start_embassies);
		writer.finish();
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<StartUnit>(0x8, &[("count", 0x0), ("unit_type", 0x4)]);
		crate::engine::check_layout::<LeaderInfo>(
			0x6c,
			&[
				("unread", 0x00),
				("custom_civ_data", 0x04),
				("human", 0x08),
				("name", 0x0c),
				("start_units", 0x34),
				("gender", 0x38),
				("start_techs", 0x3c),
				("difficulty", 0x40),
				("initial_era", 0x44),
				("start_cash", 0x48),
				("government", 0x4c),
				("start_tech_count", 0x50),
				("start_unit_count", 0x54),
				("civ", 0x58),
				("color", 0x5c),
				("skip_first_turn", 0x60),
				("record_version", 0x64),
				("start_embassies", 0x68),
			],
		);
	}
}
