//! The scenario's map sections that put things on the map: CITY, CLNY, SLOC
//! and UNIT. Their readers keep what is left of a record's length in a
//! local, so their records start with a field. The arrays are allocated
//! with a count before them, as new[] of objects with a destructor, and
//! each record constructed by reset. Their writes (writer.rs) are native,
//! beside the readers; no caller in the game writes these sections: the
//! save's and the network transfer's masks leave them out. Each
//! write(file): the record's length and fields, as its reader reads them;
//! fseek's result.
//!
//! The readers (reader.rs) keep what is left of the length in their
//! argument's slot, which the length is read into. The writes write the
//! fields in the readers' order and sizes, the coordinates as one, whatever
//! the readers would skip of an older file.

use civ3_base::crt::CrtFile;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, fourcc, original_offset};

use crate::biq::reader::RecordReader;
use crate::biq::records::new_block;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;

/// The largest city reset's size takes.
const MAX_CITY_SIZE: u32 = 0xff;

/// A city of the scenario: its buildings are an array of the count's,
/// allocated by the setter (or the reader's copy of it), -1 at first.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct City {
	/// 0x00
	pub has_walls: u8,
	/// 0x01
	pub has_palace: u8,
	/// 0x02
	pub name: FixedString<24>,
	/// 0x1c, 2 from reset [guess: a civilization's]
	pub owner_type: i32,
	/// 0x20, BLDG indices: new int[building_count]
	#[hash(custom)]
	pub buildings: Option<Vec<i32>>,
	/// 0x24
	pub culture: i32,
	/// 0x28
	pub building_count: i32,
	/// 0x2c
	pub owner: i32,
	/// 0x30, 1 from reset
	pub size: i32,
	/// 0x34, -1 from reset
	pub x: i32,
	/// 0x38, -1 from reset
	pub y: i32,
	/// 0x3c [guess: town, city or metropolis]
	pub city_level: i32,
	/// 0x40, 1 from reset
	pub border_level: i32,
	/// 0x44
	pub use_auto_name: i32,
}

/// The buildings after the record's other fields, as many as their count.
impl Visit for City {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"buildings",
			self.buildings.as_deref(),
			i64::from(self.building_count),
		);
	}
}

impl City {
	pub const TAG: u32 = fourcc(b"CITY");

	/// The constructor: no buildings, then the reset.
	pub fn new() -> Self {
		let mut r = Self::default();
		r.buildings = None;
		r.reset();
		r
	}

	/// reset(): no walls, palace, name or buildings, the owner and the
	/// coordinates cleared, size 1. Returns -1, what the original leaves.
	pub fn reset(&mut self) -> u32 {
		self.has_palace = 0;
		self.has_walls = 0;
		self.name.assign_padded(b"");
		self.owner_type = 2;
		self.owner = 0;
		self.buildings = None;
		self.building_count = 0;
		self.culture = 0;
		self.size = clamp_int(1, 1, MAX_CITY_SIZE as i32);
		self.city_level = 0;
		self.x = -1;
		self.y = -1;
		self.border_level = 1;
		self.use_auto_name = 0;
		0xffff_ffff
	}

	/// The buildings' array of `n` allocated, each -1, as `rep stosd` of
	/// the count's bytes fills it.
	fn allocate_buildings(&mut self, n: u32) {
		self.buildings = new_block(n, -1);
	}

	/// set_building_count(n): the buildings freed, and n of them allocated.
	/// Returns what the original leaves: -1 if it allocates, else 0.
	pub fn set_building_count(&mut self, n: u32) -> u32 {
		self.buildings = None;
		self.building_count = n as i32;
		if n == 0 {
			return n;
		}
		self.allocate_buildings(n);
		0xffff_ffff
	}

	/// The reader (reader.rs), which keeps what is left of the length in its
	/// argument's slot. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		let _ = r.field_of(&mut self.has_walls) && r.field_of(&mut self.has_palace);
		r.field_of(&mut self.name);
		if r.field_of(&mut self.owner_type) && r.left() >= 4 {
			r.field_of(&mut self.building_count);
			let n = self.building_count as u32;
			self.buildings = None;
			if n != 0 {
				self.allocate_buildings(n);
			}
		}
		if self.building_count != 0
			&& let Some(buildings) = self.buildings.as_mut()
		{
			r.items(&mut buildings[..]);
		}
		let _ = r.field_of(&mut self.culture)
			&& r.field_of(&mut self.owner)
			&& r.field_of(&mut self.size);
		r.span(&mut *self, original_offset!(City, "x"), 8);
		let _ = r.field_of(&mut self.city_level)
			&& r.field_of(&mut self.border_level)
			&& r.field_of(&mut self.use_auto_name);
		r.finish() as i32
	}

	/// The building count is read after it is written; the buildings are
	/// written where it is not 0 and the city has them, whatever the reader
	/// would allocate for it.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let r = &*self;
		let mut w = RecordWriter::new(file);
		w.one_field(&r.has_walls);
		w.one_field(&r.has_palace);
		w.one_field(&r.name);
		w.one_field(&r.owner_type);
		w.one_field(&r.building_count);
		let n = r.building_count as u32;
		if n != 0
			&& let Some(buildings) = r.buildings.as_deref()
		{
			// The count's buildings, as far as the array has them.
			w.items(&buildings[..(n as usize).min(buildings.len())]);
		}
		w.one_field(&r.culture);
		w.one_field(&r.owner);
		w.one_field(&r.size);
		w.span(r, original_offset!(City, "x"), 8);
		w.one_field(&r.city_level);
		w.one_field(&r.border_level);
		w.one_field(&r.use_auto_name);
		w.finish()
	}

	/// Whether the city's buildings hold the BLDG index.
	pub fn has_building(&self, building: i32) -> bool {
		let buildings = self.buildings.as_deref().unwrap_or_default();
		(0..self.building_count)
			.map_while(|i| buildings.get(i as usize))
			.any(|&b| b == building)
	}
}

/// A colony, airfield, radar tower or outpost of the scenario.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct Colony {
	/// 0x00, 2 from reset [guess: a civilization's]
	pub owner_type: i32,
	/// 0x04
	pub owner: i32,
	/// 0x08, -1 from reset
	pub x: i32,
	/// 0x0c, -1 from reset
	pub y: i32,
	/// 0x10 [guess: colony, airfield, radar tower or outpost]
	pub improvement: i32,
}

impl Colony {
	pub const TAG: u32 = fourcc(b"CLNY");

	/// The constructor is the reset.
	pub fn new() -> Self {
		let mut r = Self::default();
		r.reset();
		r
	}

	/// reset(): a civilization's (owner_type 2) without coordinates.
	/// Returns -1, what the original leaves.
	pub fn reset(&mut self) -> u32 {
		self.owner_type = 2;
		self.owner = 0;
		self.x = -1;
		self.y = -1;
		self.improvement = 0;
		0xffff_ffff
	}

	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		let _ = r.field_of(&mut self.owner_type) && r.field_of(&mut self.owner);
		r.span(&mut *self, original_offset!(Colony, "x"), 8);
		if r.left() >= 4 {
			r.field_of(&mut self.improvement);
		}
		r.finish() as i32
	}

	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.owner_type);
		w.one_field(&self.owner);
		w.span(&*self, original_offset!(Colony, "x"), 8);
		w.one_field(&self.improvement);
		w.finish()
	}
}

/// A player's starting location.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct StartLocation {
	/// 0x00, 0 from reset
	pub owner_type: i32,
	/// 0x04
	pub owner: i32,
	/// 0x08, -1 from reset
	pub x: i32,
	/// 0x0c, -1 from reset
	pub y: i32,
}

impl StartLocation {
	pub const TAG: u32 = fourcc(b"SLOC");

	/// The constructor is the reset.
	pub fn new() -> Self {
		let mut r = Self::default();
		r.reset();
		r
	}

	/// reset(): no owner and no coordinates. Returns -1, what the original
	/// leaves.
	pub fn reset(&mut self) -> u32 {
		self.owner_type = 0;
		self.owner = 0;
		self.x = -1;
		self.y = -1;
		0xffff_ffff
	}

	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		let _ = r.field_of(&mut self.owner_type) && r.field_of(&mut self.owner);
		if r.left() >= 8 {
			r.span(&mut *self, original_offset!(StartLocation, "x"), 8);
		}
		r.finish() as i32
	}

	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.owner_type);
		w.one_field(&self.owner);
		w.span(&*self, original_offset!(StartLocation, "x"), 8);
		w.finish()
	}
}

/// A unit of the scenario.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct Unit {
	/// 0x00, the name of a file before 11.07, which its reader moves to custom_name
	pub name: FixedString<32>,
	/// 0x20, 1 from reset
	pub owner_type: i32,
	/// 0x24, an EXPR index, 1 from reset
	pub experience: i32,
	/// 0x28, 75 from reset
	pub owner: i32,
	/// 0x2c, a PRTO index
	pub unit_type: i32,
	/// 0x30, -1 from reset
	pub ai_strategy: i32,
	/// 0x34, -1 from reset
	pub x: i32,
	/// 0x38, -1 from reset
	pub y: i32,
	/// 0x3c
	pub custom_name: FixedString<57>,
	/// 0x78
	pub use_civ_king: i32,
}

impl Unit {
	pub const TAG: u32 = fourcc(b"UNIT");

	/// Reset's owner [what it stands for: not known].
	pub const DEFAULT_OWNER: i32 = 75;

	/// The constructor is the reset.
	pub fn new() -> Self {
		let mut r = Self::default();
		r.reset();
		r
	}

	/// reset(): no names, a barbarian (owner_type 1) of the default owner,
	/// regular (1), without coordinates. The original leaves the custom
	/// name's address, as strncpy leaves it, which no caller reads.
	pub fn reset(&mut self) {
		self.name.assign_padded(b"");
		self.owner_type = 1;
		self.experience = 1;
		self.ai_strategy = -1;
		self.x = -1;
		self.y = -1;
		self.owner = Self::DEFAULT_OWNER;
		self.unit_type = 0;
		self.custom_name.assign_padded(b"");
		self.use_civ_king = 0;
	}

	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		r.field_of(&mut self.name);
		let _ = r.field_of(&mut self.owner_type)
			&& r.field_of(&mut self.experience)
			&& r.field_of(&mut self.owner)
			&& r.field_of(&mut self.unit_type)
			&& r.field_of(&mut self.ai_strategy);
		r.span(&mut *self, original_offset!(Unit, "x"), 8);
		r.field_of(&mut self.custom_name);
		if r.left() >= 4 {
			r.field_of(&mut self.use_civ_king);
		}
		r.finish() as i32
	}

	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let r = &*self;
		let mut w = RecordWriter::new(file);
		w.one_field(&r.name);
		w.one_field(&r.owner_type);
		w.one_field(&r.experience);
		w.one_field(&r.owner);
		w.one_field(&r.unit_type);
		w.one_field(&r.ai_strategy);
		w.span(r, original_offset!(Unit, "x"), 8);
		w.one_field(&r.custom_name);
		w.one_field(&r.use_civ_king);
		w.finish()
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<City>(
			0x48,
			&[
				("has_walls", 0x00),
				("has_palace", 0x01),
				("name", 0x02),
				("owner_type", 0x1c),
				("buildings", 0x20),
				("culture", 0x24),
				("building_count", 0x28),
				("owner", 0x2c),
				("size", 0x30),
				("x", 0x34),
				("y", 0x38),
				("city_level", 0x3c),
				("border_level", 0x40),
				("use_auto_name", 0x44),
			],
		);
		crate::engine::check_layout::<Colony>(
			0x14,
			&[
				("owner_type", 0x00),
				("owner", 0x04),
				("x", 0x08),
				("y", 0x0c),
				("improvement", 0x10),
			],
		);
		crate::engine::check_layout::<StartLocation>(
			0x10,
			&[
				("owner_type", 0x00),
				("owner", 0x04),
				("x", 0x08),
				("y", 0x0c),
			],
		);
		crate::engine::check_layout::<Unit>(
			0x7c,
			&[
				("name", 0x00),
				("owner_type", 0x20),
				("experience", 0x24),
				("owner", 0x28),
				("unit_type", 0x2c),
				("ai_strategy", 0x30),
				("x", 0x34),
				("y", 0x38),
				("custom_name", 0x3c),
				("use_civ_king", 0x78),
			],
		);
	}
}
