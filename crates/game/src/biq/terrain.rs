//! The scenario's terrains, its TERR section: always 14 records, by the
//! terrain types of the tiles (Tile's desert to ocean), whose fields are
//! the file's from the record's length on.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::fread;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString, fourcc, original_offset, string};
use civ3_core::process::debug_output;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::biq::reader::RecordReader;
use crate::biq::records::{new_block, read_record, resize_array};
use crate::biq::version::Version;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;
use crate::scenario::Scenario;
use crate::state::Cx;

string!(str_bic_error_terr = b"BIC_ERROR_TERR");
string!(str_marsh = b"Marsh");
string!(str_terr_v11_10 = b"[Scenario::loadTERR()]: Setting up data added in v11.10\n");
string!(str_terr_v11_12 = b"[Scenario::loadTERR()]: Setting up data added in v11.12\n");
string!(str_terr_v3_09 = b"[Scenario::loadTERR()]: Setting up data added in v3.09\n");
string!(str_terr_v3_13 = b"[Scenario::loadTERR()]: Setting up data added in v3.13\n");
string!(str_volcano = b"Volcano");

/// The bytes of a terrain's name.
const name_size: usize = 32;

/// The bytes of `count` bits, as the original rounds them (`sar`).
fn bit_bytes(count: i32) -> u32 {
	((count as u32 + 7) as i32 >> 3) as u32
}

/// New bits, zeroed, for `count` resources.
fn new_bits(t: &mut Terrain, count: i32) {
	t.resource_bits_borrowed = 0;
	t.resource_bits = new_block(bit_bytes(count), 0);
}

/// The bits a terrain owns are freed; borrowed ones are not (here no
/// terrain shares another's: the bits are its own either way).
fn free_bits(t: &mut Terrain) {
	t.resource_bits = None;
}

/// Of the 13 first terrains, those with a landmark (Terrain::Index).
fn has_landmark(index: u32) -> bool {
	index == Terrain::desert
		|| index == Terrain::plains
		|| index == Terrain::grassland
		|| index == Terrain::hills
		|| index == Terrain::mountains
		|| index == Terrain::forest
		|| index == Terrain::sea
}

/// A terrain. The tiles read their yields, bonuses and movement cost of it,
/// those of `landmark_*` for a landmark tile.
#[derive(Fields, Clone, Default, PartialEq)]
pub struct Terrain {
	/// 0x00, 0 while `resource_bits` is the terrain's own, which it frees
	pub resource_bits_borrowed: u32,
	/// 0x04, of the record's length, the bytes not read
	pub unread: u32,
	/// 0x08, a bit per GOOD record that can appear on it, or null
	#[hash(custom)]
	pub resource_bits: Option<Vec<u8>>,
	/// 0x0c
	pub name: FixedString<32>,
	/// 0x2c
	pub civilopedia_entry: FixedString<32>,
	/// 0x4c
	pub irrigation_bonus: i32,
	/// 0x50
	pub mining_bonus: i32,
	/// 0x54
	pub road_bonus: i32,
	/// 0x58, in percent
	pub defence_bonus: i32,
	/// 0x5c
	pub movement_cost: i32,
	/// 0x60, the bits of `resource_bits`
	pub resource_count: i32,
	/// 0x64
	pub food: i32,
	/// 0x68
	pub shields: i32,
	/// 0x6c
	pub commerce: i32,
	/// 0x70, -1 or another index [guess: a TFRM record's]
	pub worker_job: i32,
	/// 0x74, -1 or another index [guess: a TERR record's]
	pub pollution_effect: i32,
	/// 0x78
	pub allow_cities: u8,
	/// 0x79
	pub allow_colonies: u8,
	/// 0x7a
	pub impassable: u8,
	/// 0x7b
	pub impassable_by_wheeled: u8,
	/// 0x7c
	pub allow_airfields: u8,
	/// 0x7d
	pub allow_forts: u8,
	/// 0x7e
	pub allow_outposts: u8,
	/// 0x7f
	pub allow_radar_towers: u8,
	/// 0x80, 3 in conquests.biq
	pub unknown_80: i32,
	/// 0x84
	pub landmark_enabled: u8,
	/// 0x88
	pub landmark_food: i32,
	/// 0x8c
	pub landmark_shields: i32,
	/// 0x90
	pub landmark_commerce: i32,
	/// 0x94
	pub landmark_irrigation_bonus: i32,
	/// 0x98, the writer writes it again after the landmark's names
	pub landmark_mining_bonus: i32,
	/// 0x9c
	pub landmark_road_bonus: i32,
	/// 0xa0
	pub landmark_movement_cost: i32,
	/// 0xa4
	pub landmark_defence_bonus: i32,
	/// 0xa8
	pub landmark_name: FixedString<32>,
	/// 0xc8
	pub landmark_civilopedia_entry: FixedString<32>,
	/// 0xe8, by Terrain::Flags
	pub flags: u32,
	/// 0xec
	pub disease_strength: i32,
}

/// The resources' bits after the record's other fields, a bit per resource
/// the record counts.
impl Visit for Terrain {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.fields(self);
		h.array(
			"resource_bits",
			self.resource_bits.as_deref(),
			(i64::from(self.resource_count) + 7) / 8,
		);
	}
}

impl Terrain {
	pub const tag: u32 = fourcc(b"TERR");

	// The bits of `flags`; the others are what the file has (Terrain::Flags).
	pub const impassable_flag: u32 = 0x1;
	pub const impassable_by_wheeled_flag: u32 = 0x2;
	pub const causes_disease: u32 = 0x4;
	/// A city with the building that cures disease (its flag 8) is spared it
	/// [guess: an aqueduct].
	pub const disease_cured: u32 = 0x8;

	// The records by index, as the 14 of every scenario are (Terrain::Index).
	pub const desert: u32 = 0;
	pub const plains: u32 = 1;
	pub const grassland: u32 = 2;
	pub const tundra: u32 = 3;
	pub const flood_plain: u32 = 4;
	pub const hills: u32 = 5;
	pub const mountains: u32 = 6;
	pub const forest: u32 = 7;
	pub const jungle: u32 = 8;
	pub const marsh: u32 = 9;
	pub const volcano: u32 = 10;
	pub const coast: u32 = 11;
	pub const sea: u32 = 12;
	pub const ocean: u32 = 13;
	pub const count: u32 = 14;

	/// The disease strength of a record that has none in the file.
	pub const default_disease_strength: i32 = 50;

	/// The constructor: no name, no bonuses or yields, no resources, no job
	/// or pollution, every building allowed but no impassability, the
	/// default disease strength, no flags, and 3 in unknown_80. The
	/// original clears only the low four bits of flags and leaves the
	/// landmark's fields unset until read or defaulted (where strncpy
	/// leaves byte 31 untouched); they are zeroed so that legacy.bic
	/// reloads and BIQ writes read no unset heap bytes.
	pub fn new() -> Self {
		let mut t = Self::default();
		t.resource_bits_borrowed = 0;
		t.unread = 0;
		t.resource_bits = None;
		t.name.assign_padded(b"");
		t.civilopedia_entry.assign_padded(b"");
		t.irrigation_bonus = clamp_int(0, 0, 25);
		t.mining_bonus = clamp_int(0, 0, 25);
		t.road_bonus = clamp_int(0, 0, 25);
		t.defence_bonus = clamp_int(0, -100, 1000);
		t.movement_cost = clamp_int(0, 0, 1000);
		free_bits(&mut t);
		t.resource_bits = None;
		t.resource_count = 0;
		t.food = clamp_int(0, 0, 25);
		t.shields = clamp_int(0, 0, 25);
		t.commerce = clamp_int(0, 0, 25);
		t.impassable = 0;
		t.worker_job = -1;
		t.pollution_effect = -1;
		t.impassable_by_wheeled = 0;
		t.allow_cities = 1;
		t.allow_colonies = 1;
		t.allow_airfields = 1;
		t.allow_forts = 1;
		t.allow_outposts = 1;
		t.allow_radar_towers = 1;
		t.disease_strength = Self::default_disease_strength;
		t.landmark_enabled = 0;
		t.landmark_food = 0;
		t.landmark_shields = 0;
		t.landmark_commerce = 0;
		t.landmark_irrigation_bonus = 0;
		t.landmark_mining_bonus = 0;
		t.landmark_road_bonus = 0;
		t.landmark_movement_cost = 0;
		t.landmark_defence_bonus = 0;
		t.landmark_name.assign_padded(b"");
		t.landmark_civilopedia_entry.assign_padded(b"");
		t.flags = 0;
		t.unknown_80 = 3;
		t
	}

	/// share_resource_count(other): for a terrain without bits, the count
	/// of `other`'s and zeroed bits of its own (the TERR reader's for the
	/// marsh and the volcano of an older file). The original leaves the bits
	/// it had, or 0, in eax.
	pub fn share_resource_count(&mut self, other: &Terrain) {
		if self.resource_bits.is_some() {
			return;
		}
		let count = other.resource_count;
		self.resource_bits = None;
		self.resource_count = count;
		if count == 0 {
			return;
		}
		new_bits(self, count);
	}

	/// default_landmark(index): the landmark's yields, bonuses, movement
	/// cost and names those of the terrain itself, the names copied as a
	/// plain strncpy would, without their last byte; and whether the terrain
	/// at `index` has one. Returns the index.
	pub fn default_landmark(&mut self, index: u32) -> u32 {
		self.landmark_food = self.food;
		self.landmark_shields = self.shields;
		self.landmark_commerce = self.commerce;
		self.landmark_irrigation_bonus = self.irrigation_bonus;
		self.landmark_road_bonus = self.road_bonus;
		self.landmark_movement_cost = self.movement_cost;
		self.landmark_mining_bonus = self.mining_bonus;
		self.landmark_defence_bonus = self.defence_bonus;
		self.landmark_name.assign_n(&self.name.chars, name_size - 1);
		self.landmark_civilopedia_entry
			.assign_n(&self.civilopedia_entry.chars, name_size - 1);
		self.landmark_enabled = u8::from(index < Self::ocean && has_landmark(index));
		index
	}

	/// set_resource_count(count, allocate): the bits freed if they are the
	/// terrain's own, and the count set; for a count other than 0, new
	/// zeroed bits if `allocate`, else none, borrowed. Returns what the
	/// original leaves in eax: 0, or the count when it does not allocate.
	/// The destructor is the count's 0.
	pub fn set_resource_count(&mut self, count: i32, allocate_flag: u32) -> u32 {
		let allocate = allocate_flag & 0xff != 0;
		free_bits(self);
		self.resource_bits = None;
		self.resource_count = count;
		if count == 0 {
			return 0;
		}
		if !allocate {
			self.resource_bits_borrowed = 1;
			return count as u32;
		}
		new_bits(self, count);
		0
	}

	// The flags' setters: whether it causes disease and whether the
	// building that cures it does, and its strength. They return the value
	// they set.

	pub fn set_causes_disease(&mut self, enabled: u32) -> u32 {
		if enabled & 0xff != 0 {
			self.flags |= Self::causes_disease;
		} else {
			self.flags &= !Self::causes_disease;
		}
		self.flags
	}

	pub fn set_disease_cured(&mut self, enabled: u32) -> u32 {
		if enabled & 0xff != 0 {
			self.flags |= Self::disease_cured;
		} else {
			self.flags &= !Self::disease_cured;
		}
		self.flags
	}

	pub fn set_disease_strength(&mut self, strength: u32) -> u32 {
		self.disease_strength = strength as i32;
		strength
	}

	/// read(stream): the record from its length on, with new bits for the
	/// resources when the record has their count; the flags of a record
	/// that lacks them made from its impassability, and the default disease
	/// strength. Returns fseek's result.
	pub fn read(&mut self, stream: &mut CrtFile) -> i32 {
		// The argument's slot, where the original keeps the count of
		// resources and reads the dword the record has before its flags.
		let mut slot: u32 = 0;
		let mut r = RecordReader::new(stream, self.unread);
		r.read_length();
		if r.left() >= 4 {
			r.field_of(&mut self.resource_count);
			let count = self.resource_count;
			slot = count as u32;
			free_bits(self);
			self.resource_bits = None;
			self.resource_count = count;
			if count != 0 {
				new_bits(self, count);
			}
		}
		if self.resource_count != 0 {
			if let Some(bits) = self.resource_bits.as_mut() {
				r.field(&mut bits[..]);
			}
		}
		if r.field_of(&mut self.name) {
			r.field_of(&mut self.civilopedia_entry);
		}
		let _ = r.field_of(&mut self.irrigation_bonus)
			&& r.field_of(&mut self.mining_bonus)
			&& r.field_of(&mut self.road_bonus)
			&& r.field_of(&mut self.defence_bonus)
			&& r.field_of(&mut self.movement_cost);
		// The yields as one read.
		r.span(&mut *self, original_offset!(Terrain, "food"), 0xc);
		let _ = r.field_of(&mut self.worker_job) && r.field_of(&mut self.pollution_effect);
		let _ = r.field_of(&mut self.allow_cities)
			&& r.field_of(&mut self.allow_colonies)
			&& r.field_of(&mut self.impassable)
			&& r.field_of(&mut self.impassable_by_wheeled)
			&& r.field_of(&mut self.allow_airfields)
			&& r.field_of(&mut self.allow_forts)
			&& r.field_of(&mut self.allow_outposts)
			&& r.field_of(&mut self.allow_radar_towers);
		if !r.field_of(&mut self.unknown_80) {
			self.unknown_80 = 0;
		}
		r.field_of(&mut self.landmark_enabled);
		let _ = r.field_of(&mut self.landmark_food)
			&& r.field_of(&mut self.landmark_shields)
			&& r.field_of(&mut self.landmark_commerce)
			&& r.field_of(&mut self.landmark_irrigation_bonus)
			&& r.field_of(&mut self.landmark_mining_bonus)
			&& r.field_of(&mut self.landmark_road_bonus)
			&& r.field_of(&mut self.landmark_movement_cost)
			&& r.field_of(&mut self.landmark_defence_bonus);
		if r.field_of(&mut self.landmark_name) {
			r.field_of(&mut self.landmark_civilopedia_entry);
		}
		// A dword that nothing keeps, then the flags.
		if !(r.field_of(&mut slot) && r.field_of(&mut self.flags)) {
			let mut flags = self.flags;
			flags = if self.impassable != 0 {
				flags | Self::impassable_flag
			} else {
				flags & !Self::impassable_flag
			};
			flags = if self.impassable_by_wheeled != 0 {
				flags | Self::impassable_by_wheeled_flag
			} else {
				flags & !Self::impassable_by_wheeled_flag
			};
			self.flags = flags & !(Self::causes_disease | Self::disease_cured);
		}
		if r.left() >= 4 {
			r.field_of(&mut self.disease_strength);
		} else {
			self.disease_strength = Self::default_disease_strength;
		}
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order: the resources' count, then their bits where the record has
	/// both a count and bits; unknown_80 set to 3 first, as the constructor
	/// has it; and in the place of the dword that the reader drops,
	/// landmark_mining_bonus again, copied to a local and written from
	/// there. Returns fseek's result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.resource_count);
		let n = self.resource_count;
		if n != 0 {
			if let Some(bits) = &self.resource_bits {
				let size = (bit_bytes(n) as usize).min(bits.len());
				w.field(&bits[..size]);
			}
		}
		w.one_field(&self.name);
		w.one_field(&self.civilopedia_entry);
		w.one_field(&self.irrigation_bonus);
		w.one_field(&self.mining_bonus);
		w.one_field(&self.road_bonus);
		w.one_field(&self.defence_bonus);
		w.one_field(&self.movement_cost);
		w.span(&*self, original_offset!(Terrain, "food"), 0xc);
		w.one_field(&self.worker_job);
		w.one_field(&self.pollution_effect);
		w.one_field(&self.allow_cities);
		w.one_field(&self.allow_colonies);
		w.one_field(&self.impassable);
		w.one_field(&self.impassable_by_wheeled);
		w.one_field(&self.allow_airfields);
		w.one_field(&self.allow_forts);
		w.one_field(&self.allow_outposts);
		w.one_field(&self.allow_radar_towers);
		self.unknown_80 = 3;
		w.one_field(&self.unknown_80);
		w.one_field(&self.landmark_enabled);
		w.one_field(&self.landmark_food);
		w.one_field(&self.landmark_shields);
		w.one_field(&self.landmark_commerce);
		w.one_field(&self.landmark_irrigation_bonus);
		w.one_field(&self.landmark_mining_bonus);
		w.one_field(&self.landmark_road_bonus);
		w.one_field(&self.landmark_movement_cost);
		w.one_field(&self.landmark_defence_bonus);
		w.one_field(&self.landmark_name);
		w.one_field(&self.landmark_civilopedia_entry);
		let again = self.landmark_mining_bonus;
		w.one_field(&again);
		w.one_field(&self.flags);
		w.one_field(&self.disease_strength);
		w.finish()
	}

	/// Whether it has its bits of the resources that can appear on it.
	pub fn has_resource_bits(&self) -> bool {
		self.resource_bits.is_some()
	}

	/// Its disease (0x005e8d10): whether it causes it, 1 or 0.
	pub fn get_causes_disease(&self) -> i32 {
		i32::from(self.flags & Self::causes_disease != 0)
	}

	/// Its disease's strength (0x005e8d50).
	pub fn get_disease_strength(&self) -> i32 {
		self.disease_strength
	}

	/// Whether the cure spares its cities (0x005e8d70).
	pub fn get_disease_cured(&self) -> i32 {
		i32::from(self.flags & Self::disease_cured != 0)
	}

	/// Its name, in place.
	pub fn get_name(&self) -> &[u8] {
		self.name.view()
	}

	/// Its landmark's name, in place.
	pub fn get_landmark_name(&self) -> &[u8] {
		self.landmark_name.view()
	}
}

impl Scenario {
	/// resize(count), the scenario's (records.rs); the TERR section's reader
	/// always makes 14.
	pub fn terrains_resize(&mut self, count: i32) -> u32 {
		resize_array(
			&mut self.terrains,
			&mut self.terrain_count,
			count,
			Terrain::new,
		)
	}

	/// The TERR section's reader: its tag again and count, the array of 14
	/// made, and the records read. A file of 12 lacks the marsh and the
	/// volcano, whose records are left as constructed, and is of the old
	/// format; one of another count is an error, after which its records are
	/// read into the 14 all the same, as many as it has (the original reads
	/// a count above 14 past the array; here those records are read into
	/// records of their own, which go after). Then what files of older
	/// versions lack, version by version.
	pub fn read_terrains(cx: &mut Cx<'_>, file: &mut CrtFile) {
		// The tag and the count, which fread fills, are in the frame, and
		// the calls below them.
		let _tag = read_dword(file);
		cx.gs.scenario.old_format = 0;
		let count = read_dword(file) as i32;
		if count == 12 {
			cx.gs.scenario.terrains_resize(Terrain::count as i32);
			cx.gs.scenario.old_format = 1;
			for i in 0..12 {
				let index = if i < Terrain::marsh { i } else { i + 2 };
				read_terrain(&mut cx.gs.scenario, index, file);
			}
		} else {
			if count != Terrain::count as i32 {
				text_param_int(cx.es, 0, Terrain::count as i32);
				text_param_string(cx.es, 0, cx.gs.scenario.load_path.view(), -1, -1);
				cx.ui.error(cx.gs, cx.es, str_bic_error_terr.get(), 1);
			}
			cx.gs.scenario.terrains_resize(Terrain::count as i32);
			for i in 0..count {
				if !read_terrain(&mut cx.gs.scenario, i as u32, file) {
					break;
				}
			}
		}
		let s = &mut *cx.gs.scenario;
		let version = Version::of(s);
		// The resize always makes the 14.
		let Some(terrains) = s.terrains.as_mut() else {
			return;
		};
		let terrain = |index: u32| index as usize;
		if version.unrounded_at_most(12.03) {
			for (index, cured) in [
				(Terrain::marsh, false),
				(Terrain::jungle, false),
				(Terrain::flood_plain, true),
			] {
				let t = &mut terrains[terrain(index)];
				t.set_causes_disease(1);
				t.set_disease_strength(Terrain::default_disease_strength as u32);
				t.set_disease_cured(u32::from(cured));
			}
		}
		if version.below(12.0) {
			let (first, rest) = terrains.split_at_mut(1);
			rest[terrain(Terrain::marsh) - 1].share_resource_count(&first[0]);
			rest[terrain(Terrain::volcano) - 1].share_resource_count(&first[0]);
			let volcano = &mut terrains[terrain(Terrain::volcano)];
			volcano.allow_cities = 0;
			volcano.allow_colonies = 0;
			volcano.impassable = 1;
			volcano.impassable_by_wheeled = 1;
			volcano.allow_airfields = 0;
			volcano.allow_forts = 0;
			volcano.allow_outposts = 0;
			volcano.allow_radar_towers = 0;
			let marsh = &mut terrains[terrain(Terrain::marsh)];
			marsh.allow_cities = 0;
			marsh.allow_colonies = 0;
			marsh.impassable = 0;
			marsh.impassable_by_wheeled = 1;
			marsh.allow_airfields = 0;
			marsh.allow_forts = 1;
			marsh.allow_outposts = 1;
			marsh.allow_radar_towers = 0;
			terrains[terrain(Terrain::volcano)].movement_cost = 9;
			terrains[terrain(Terrain::marsh)].movement_cost = 2;
			terrains[terrain(Terrain::volcano)]
				.name
				.assign_padded(str_volcano.get());
			terrains[terrain(Terrain::marsh)]
				.name
				.assign_padded(str_marsh.get());
		}
		if version.below(12.02) {
			for i in 0..Terrain::count {
				terrains[terrain(i)].default_landmark(i);
			}
		}
		if version.below(3.09) {
			debug_output(str_terr_v3_09.get());
			for i in [
				Terrain::mountains,
				Terrain::coast,
				Terrain::sea,
				Terrain::ocean,
			] {
				terrains[terrain(i)].allow_cities = 0;
			}
		}
		if version.below(3.13) {
			debug_output(str_terr_v3_13.get());
			for i in [Terrain::coast, Terrain::sea, Terrain::ocean] {
				terrains[terrain(i)].allow_colonies = 0;
			}
		}
		if version.below(11.10) {
			debug_output(str_terr_v11_10.get());
			terrains[terrain(Terrain::mountains)].impassable_by_wheeled = 1;
			terrains[terrain(Terrain::jungle)].impassable_by_wheeled = 1;
		}
		if version.below(11.12) {
			debug_output(str_terr_v11_12.get());
			for i in [Terrain::coast, Terrain::sea, Terrain::ocean] {
				let t = &mut terrains[terrain(i)];
				t.allow_airfields = 0;
				t.allow_forts = 0;
				t.allow_outposts = 0;
				t.allow_radar_towers = 0;
			}
		}
	}
}

/// The record at `index` read, or where the array has none there (a count
/// above 14), a record of its own, so that the file moves on as the
/// original's does; false where none was, past the file's end.
fn read_terrain(s: &mut Scenario, index: u32, file: &mut CrtFile) -> bool {
	read_record(&mut s.terrains, index as usize, file, |t, file| {
		t.read(file);
	})
}

/// `fread(&x, 4, 1, file)` into a dword of the frame that was 0: a file
/// that ends inside it leaves the bytes it lacks.
fn read_dword(file: &mut CrtFile) -> u32 {
	let mut bytes = [0u8; 4];
	fread(&mut bytes, 4, 1, file);
	u32::from_le_bytes(bytes)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Terrain>(
			0xf0,
			&[
				("resource_bits_borrowed", 0x00),
				("unread", 0x04),
				("resource_bits", 0x08),
				("name", 0x0c),
				("civilopedia_entry", 0x2c),
				("irrigation_bonus", 0x4c),
				("mining_bonus", 0x50),
				("road_bonus", 0x54),
				("defence_bonus", 0x58),
				("movement_cost", 0x5c),
				("resource_count", 0x60),
				("food", 0x64),
				("shields", 0x68),
				("commerce", 0x6c),
				("worker_job", 0x70),
				("pollution_effect", 0x74),
				("allow_cities", 0x78),
				("allow_colonies", 0x79),
				("impassable", 0x7a),
				("impassable_by_wheeled", 0x7b),
				("allow_airfields", 0x7c),
				("allow_forts", 0x7d),
				("allow_outposts", 0x7e),
				("allow_radar_towers", 0x7f),
				("unknown_80", 0x80),
				("landmark_enabled", 0x84),
				("landmark_food", 0x88),
				("landmark_shields", 0x8c),
				("landmark_commerce", 0x90),
				("landmark_irrigation_bonus", 0x94),
				("landmark_mining_bonus", 0x98),
				("landmark_road_bonus", 0x9c),
				("landmark_movement_cost", 0xa0),
				("landmark_defence_bonus", 0xa4),
				("landmark_name", 0xa8),
				("landmark_civilopedia_entry", 0xc8),
				("flags", 0xe8),
				("disease_strength", 0xec),
			],
		);
	}
}
