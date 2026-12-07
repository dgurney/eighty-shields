//! A scenario's BLDG record, a building type: its fields as in the BIQ file,
//! which the record's reader and write take from the length on. The
//! scenario's buildings, its BLDG section: a record's init, reader and
//! write, the array's resize and the section's reader.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::fread;
use civ3_base::{Fields, FixedString, fourcc, original_offset};

use crate::biq::reader::RecordReader;
use crate::biq::records::{read_record, resize_records};
use crate::biq::version::Version;
use crate::biq::writer::RecordWriter;
use crate::game::clamp_int;
use crate::scenario::Scenario;
use crate::state::GameState;

const STR_BUILDINGS_ADDED_2_08: &[u8] = b"[Scenario::loadBLDG()]: Setting up data added in v2.08\n";

const STR_BUILDINGS_REMOVED_11_18: &[u8] =
	b"[Scenario::loadBLDG()]: Setting up data removed in v11.18\n";
const STR_NEW_BUILDING: &[u8] = b"New Building";

/// The editor's limits of the fields that the init gives with clamp_int
/// (the value, the least, the most), in the order of their calls: cost to
/// defence_bonus, maintenance to unhappy, required_building_count to
/// production.
const CLAMPS: [(i32, i32, i32); 15] = [
	(0, 0, 1000),
	(0, -100, 100),
	(0, 0, 1000),
	(0, 0, 1000),
	(0, 0, 1000),
	(0, 0, 100),
	(0, 0, 255),
	(0, 0, 255),
	(0, 0, 255),
	(0, 0, 255),
	(1, 1, 25),
	(0, 0, 1000),
	(0, 0, 1000),
	(0, -100, 100),
	(0, 0, 100),
];

/// The scenario versions (major + minor / 100) before which the section's
/// reader converts what a version added or removed.
const ADDED_IN: f32 = 2.08;
const REMOVED_IN: f32 = 11.18;

#[derive(Fields, Clone, Default, PartialEq)]
pub struct Building {
	/// 0x000, the record's length, then what is left of it
	pub unread: u32,
	/// 0x004
	pub description: FixedString<64>,
	/// 0x044
	pub name: FixedString<32>,
	/// 0x064, the Civilopedia's key, BLDG_Palace
	pub civilopedia: FixedString<32>,
	/// 0x084, a building, or -1
	pub doubles_happiness_of: i32,
	/// 0x088, a building, or -1
	pub gain_in_every_city: i32,
	/// 0x08c, a building, or -1
	pub gain_on_continent: i32,
	/// 0x090, or -1
	pub required_building: i32,
	/// 0x094, in tens of shields
	pub cost: i32,
	/// 0x098
	pub culture: i32,
	/// 0x09c
	pub bombard_defence: i32,
	/// 0x0a0
	pub naval_bombard_defence: i32,
	/// 0x0a4
	pub defence_bonus: i32,
	/// 0x0a8
	pub naval_defence_bonus: i32,
	/// 0x0ac
	pub maintenance: i32,
	/// 0x0b0
	pub happy_all_cities: i32,
	/// 0x0b4
	pub happy: i32,
	/// 0x0b8
	pub unhappy_all_cities: i32,
	/// 0x0bc
	pub unhappy: i32,
	/// 0x0c0, 1 to 25
	pub required_building_count: i32,
	/// 0x0c4
	pub air_power: i32,
	/// 0x0c8
	pub naval_power: i32,
	/// 0x0cc
	pub pollution: i32,
	/// 0x0d0
	pub production: i32,
	/// 0x0d4, or -1
	pub required_government: i32,
	/// 0x0d8, or -1 (the section's reader makes anything below -1)
	pub spaceship_part: i32,
	/// 0x0dc, or -1
	pub required_tech: i32,
	/// 0x0e0, a tech, or -1
	pub obsolete_by: i32,
	/// 0x0e4, GOOD records, or -1; read as one field
	pub required_resources: [i32; 2],
	/// 0x0ec, Building::Flag
	pub flags: u32,
	/// 0x0f0, Building::Characteristic
	pub characteristics: u32,
	/// 0x0f4
	pub small_wonder_flags: u32,
	/// 0x0f8
	pub wonder_flags: u32,
	/// 0x0fc
	pub armies_required: i32,
	/// 0x100, a bit per flavour
	pub flavours: u32,
	/// 0x104, the record's: Building::current_format once read
	pub format: i32,
	/// 0x108, a PRTO record, or -1
	pub unit_produced: i32,
	/// 0x10c
	pub unit_frequency: i32,
}

impl Building {
	pub const TAG: u32 = fourcc(b"BLDG");

	/// The format the reader leaves in `format`; it converts a record of an
	/// older one (below 3, below 4, and 0).
	pub const CURRENT_FORMAT: i32 = 4;

	// The bits of `flags` that code here names (Building::Flag).
	/// The palace: the section's reader leaves it on the first building only.
	pub const CENTER_OF_EMPIRE: u32 = 1 << 0;
	/// The city's new land units are veterans (city_unit_experience).
	pub const VETERAN_LAND_UNITS: u32 = 1 << 1;
	/// Half as much science again in the city.
	pub const RESEARCH_50: u32 = 1 << 2;
	pub const LUXURY_50: u32 = 1 << 3;
	pub const TAX_50: u32 = 1 << 4;
	/// Mass transit [likely].
	pub const REMOVES_POPULATION_POLLUTION: u32 = 1 << 5;
	pub const REDUCES_BUILDINGS_POLLUTION: u32 = 1 << 6;
	/// A courthouse.
	pub const REDUCES_CITY_CORRUPTION: u32 = 1 << 8;
	/// A granary [likely]: a city that changes level keeps some food.
	pub const DOUBLES_CITY_GROWTH: u32 = 1 << 9;
	/// A marketplace's luxuries make more faces happy.
	pub const INCREASES_LUXURY_TRADE: u32 = 1 << 10;
	/// A city grows past the town's size with it (an aqueduct).
	pub const ALLOWS_CITY_LEVEL_2: u32 = 1 << 11;
	/// And past the city's (a hospital).
	pub const ALLOWS_CITY_LEVEL_3: u32 = 1 << 12;
	/// The shields' bonus of the building it requires is its own.
	pub const REPLACES_OTHER_BUILDINGS: u32 = 1 << 13;
	/// A river or a lake within the city's 21 tiles.
	pub const MUST_BE_NEAR_WATER: u32 = 1 << 14;
	pub const MUST_BE_NEAR_RIVER: u32 = 1 << 15;
	/// A nuclear plant: in disorder, one in ten melts down (city_meltdown).
	pub const MELTS_DOWN: u32 = 1 << 16;
	pub const VETERAN_SEA_UNITS: u32 = 1 << 17;
	pub const VETERAN_AIR_UNITS: u32 = 1 << 18;
	/// It turns shields into gold.
	pub const CAPITALIZATION: u32 = 1 << 19;
	pub const ALLOWS_WATER_TRADE: u32 = 1 << 20;
	pub const ALLOWS_AIR_TRADE: u32 = 1 << 21;
	/// A quarter of the city's size, each (city_add_war_weariness).
	pub const REDUCES_WAR_WEARINESS: u32 = 1 << 22;
	/// Its tiles in water yield more shields, food or commerce: the city's
	/// tiles are summed again when it is added or removed.
	pub const WATER_YIELDS: u32 = 7 << 23;
	/// A special bombard of the city's tile strikes the city only with it
	/// (fighter_special_bombard); cleared in a scenario before 11.18.
	pub const TAKES_SPECIAL_BOMBARD: u32 = 1 << 26;
	/// The stealth attack's target is not chosen in its city.
	pub const STOPS_STEALTH_ATTACK: u32 = 1 << 27;
	/// A unit type that lists it teleports from its city.
	pub const UNIT_TELEPAD: u32 = 1 << 28;
	/// It makes its unit_produced every unit_frequency turns; a format
	/// before 3 had it in wonder_flags' bit 15.
	pub const PRODUCES_UNIT: u32 = 1 << 30;
	/// The resources it needs are on the city's tiles: a format before 4
	/// had it in small_wonder_flags' bit 9.
	pub const REQUIRED_RESOURCES_IN_RADIUS: u32 = 1 << 31;

	// The bits of `characteristics` that code here names
	// (Building::Characteristic): the players' wonder queries look a great
	// wonder's city up in the game's, a small wonder's in the player's.
	/// A city on a sea of more than 20 tiles builds it.
	pub const COASTAL_INSTALLATION: u32 = 1 << 0;
	pub const WONDER: u32 = 1 << 2;
	pub const SMALL_WONDER: u32 = 1 << 3;
	/// Its effect on all cities is on those of its continent.
	pub const CONTINENTAL_MOOD_EFFECTS: u32 = 1 << 4;
	pub const COMMERCIAL: u32 = 1 << 6;

	// The bits of `wonder_flags` that code here names (Building::WonderFlag),
	// by the editor's names (C3X's): the unit types' move points add a move
	// for one and two for the other to a sea unit's, and the path search
	// lets units that sink at sea and trade by sea go to sea with the first.
	pub const SAFE_SEA_TRAVEL: u32 = 1 << 0;
	pub const PLUS_ONE_SHIP_MOVEMENT: u32 = 1 << 3;
	/// One more commerce in each tile that has some.
	pub const TRADE_IN_TILES: u32 = 1 << 5;
	/// Of the commercial buildings.
	pub const PAYS_TRADE_MAINTENANCE: u32 = 1 << 7;
	pub const TWO_FREE_ADVANCES: u32 = 1 << 10;
	/// Of the buildings with a bombard_defence.
	pub const DOUBLES_CITY_DEFENCES: u32 = 1 << 12;
	pub const PLUS_TWO_SHIP_MOVEMENT: u32 = 1 << 14;
	/// Its city earns commerce of its age (city_tourism) [likely].
	pub const DRAWS_TOURISTS: u32 = 1 << 17;

	/// The bits of `characteristics` that a format of 0 kept the flavours in
	/// (bits 10 to 16, now flavours' 0 to 6).
	pub const OLD_FLAVOURS: u32 = 0x1fc00;
	/// The bits of small_wonder_flags that a scenario before 2.08 sets
	/// `REQUIRES_VICTORIOUS_ARMY` for, and the one it gives armies_required
	/// 3 for.
	pub const REQUIRES_VICTORIOUS_ARMY: u32 = 1 << 10;
	pub const BUILDS_LARGER_ARMIES: u32 = 1 << 2;
	/// The small wonders' flags of building armies without a leader and of
	/// one a capital does not build (C3X's names).
	pub const BUILDS_ARMIES_WITHOUT_LEADER: u32 = 1 << 1;
	pub const REDUCES_CORRUPTION: u32 = 1 << 5;
	/// And of the intelligence agency's spy missions (C3X's
	/// allows_spy_missions).
	pub const ALLOWS_SPY_MISSIONS: u32 = 1 << 7;
	/// And of the treasury's interest, 5% up to 50 gold a turn each (C3X's
	/// treasury_earns_5_percent).
	pub const TREASURY_INTEREST: u32 = 1 << 3;

	/// The constructor, which the resize runs for each record of a new
	/// array: the name "New Building", no key, no building, tech or resource
	/// it depends on, the editor's least values, which its limits give
	/// through clamp_int, and the current format's defaults. The description
	/// and the format are left as the zeroed heap has them.
	pub fn new() -> Self {
		let mut b = Self::default();
		b.unread = 0;
		b.name.assign_padded(STR_NEW_BUILDING);
		b.civilopedia.assign_padded(b"");
		b.required_resources[0] = -1;
		b.required_resources[1] = -1;
		b.required_building = -1;
		for (k, &(value, least, most)) in CLAMPS.iter().enumerate() {
			let limited = match k {
				0 => &mut b.cost,
				1 => &mut b.culture,
				2 => &mut b.bombard_defence,
				3 => &mut b.naval_bombard_defence,
				4 => &mut b.defence_bonus,
				5 => &mut b.maintenance,
				6 => &mut b.happy_all_cities,
				7 => &mut b.happy,
				8 => &mut b.unhappy_all_cities,
				9 => &mut b.unhappy,
				10 => &mut b.required_building_count,
				11 => &mut b.air_power,
				12 => &mut b.naval_power,
				13 => &mut b.pollution,
				_ => &mut b.production,
			};
			*limited = clamp_int(value, least, most);
			// naval_defence_bonus, which has no limit, is set with
			// defence_bonus.
			if k == 4 {
				b.naval_defence_bonus = 0;
			}
		}
		b.required_government = -1;
		b.spaceship_part = -1;
		b.required_tech = -1;
		b.gain_in_every_city = -1;
		b.gain_on_continent = -1;
		b.doubles_happiness_of = -1;
		b.obsolete_by = -1;
		b.unit_produced = -1;
		b.flags = 0;
		b.characteristics = 0;
		b.small_wonder_flags = 0;
		b.wonder_flags = 0;
		b.unit_frequency = 1;
		b.armies_required = 0;
		// Older.bic files omit flavours and OR converted bits into it;
		// start at 0 rather than reading unset heap bytes.
		b.flavours = 0;
		b
	}

	/// read(file): the record, then the conversion of an older format (a
	/// format of 0 kept the flavours in the characteristics; one below 3 a
	/// flag in the wonders', below 4 one in the small wonders'), and the
	/// rest skipped. Returns fseek's result.
	pub fn read(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, self.unread);
		r.read_length();
		r.field_of(&mut self.description);
		let _ = r.field_of(&mut self.name) && r.field_of(&mut self.civilopedia);
		// The dwords from doubles_happiness_of to obsolete_by, one at a time,
		// up to the first that does not fit.
		let mut at = original_offset!(Building, "doubles_happiness_of");
		while at <= original_offset!(Building, "obsolete_by") {
			if !r.span(&mut *self, at, 4) {
				break;
			}
			at += 4;
		}
		r.field_of(&mut self.required_resources);
		// The dwords from flags to format, as far as they fit.
		let mut all = true;
		let mut at = original_offset!(Building, "flags");
		while at <= original_offset!(Building, "format") && all {
			all = r.span(&mut *self, at, 4);
			at += 4;
		}
		if !all {
			self.format = 0;
		}
		if !r.field_of(&mut self.unit_produced) {
			self.unit_produced = -1;
		}
		if !r.field_of(&mut self.unit_frequency) {
			self.unit_frequency = 1;
		}
		if self.format == 0 && self.characteristics & Self::OLD_FLAVOURS != 0 {
			let old = self.characteristics;
			for bit in 10..=16u32 {
				if old & 1 << bit != 0 {
					self.flavours |= 1 << (bit - 10);
				}
			}
			self.characteristics = old & !Self::OLD_FLAVOURS;
		}
		let format = self.format;
		if format < 3 {
			let wonders = self.wonder_flags;
			if wonders & 0x8000 != 0 {
				self.flags |= Self::PRODUCES_UNIT;
			}
			self.wonder_flags = wonders & !0x8000;
		}
		if format < 4 {
			let small = self.small_wonder_flags;
			if small & 0x200 != 0 {
				self.flags |= Self::REQUIRED_RESOURCES_IN_RADIUS;
			}
			self.small_wonder_flags = small & !0x200;
		}
		self.format = Self::CURRENT_FORMAT;
		self.unread = r.left();
		r.finish() as i32
	}

	/// write(file): the record (writer.rs), its fields in the reader's
	/// order, the resources as one as it reads them. Returns fseek's
	/// result.
	pub fn write(&mut self, file: &mut CrtFile) -> i32 {
		let b = &*self;
		let mut w = RecordWriter::new(file);
		w.one_field(&b.description);
		w.one_field(&b.name);
		w.one_field(&b.civilopedia);
		w.one_field(&b.doubles_happiness_of);
		w.one_field(&b.gain_in_every_city);
		w.one_field(&b.gain_on_continent);
		w.one_field(&b.required_building);
		w.one_field(&b.cost);
		w.one_field(&b.culture);
		w.one_field(&b.bombard_defence);
		w.one_field(&b.naval_bombard_defence);
		w.one_field(&b.defence_bonus);
		w.one_field(&b.naval_defence_bonus);
		w.one_field(&b.maintenance);
		w.one_field(&b.happy_all_cities);
		w.one_field(&b.happy);
		w.one_field(&b.unhappy_all_cities);
		w.one_field(&b.unhappy);
		w.one_field(&b.required_building_count);
		w.one_field(&b.air_power);
		w.one_field(&b.naval_power);
		w.one_field(&b.pollution);
		w.one_field(&b.production);
		w.one_field(&b.required_government);
		w.one_field(&b.spaceship_part);
		w.one_field(&b.required_tech);
		w.one_field(&b.obsolete_by);
		w.one_field(&b.required_resources);
		w.one_field(&b.flags);
		w.one_field(&b.characteristics);
		w.one_field(&b.small_wonder_flags);
		w.one_field(&b.wonder_flags);
		w.one_field(&b.armies_required);
		w.one_field(&b.flavours);
		w.one_field(&b.format);
		w.one_field(&b.unit_produced);
		w.one_field(&b.unit_frequency);
		w.finish()
	}
}

impl Scenario {
	/// resize(count): the array freed and a new one of `count` records, each
	/// init'ed; none for a count of 0 or less, or if the allocation fails.
	/// The count is stored anyway.
	pub fn resize_buildings(&mut self, count: i32) {
		resize_records(
			&mut self.buildings,
			&mut self.building_count,
			count,
			Building::new,
		);
	}

	/// The section's reader: the tag and count, the array resized, each
	/// record read; only the first building keeps center_of_empire, and a
	/// spaceship part below -1 is -1. Then what a scenario before 2.08 lacks
	/// and one before 11.18 has, with the debugger told. The version is a
	/// float the x87 makes, compared as the original's (unrounded with 2.08,
	/// rounded to a float with 11.18).
	pub fn read_buildings(&mut self, file: &mut CrtFile) {
		// The tag and the count, `fread(&x, 4, 1, f)` each; a file that ends
		// inside the count leaves its 0.
		let mut tag = [0u8; 4];
		let mut count = [0u8; 4];
		fread(&mut tag, 4, 1, file);
		fread(&mut count, 4, 1, file);
		self.resize_buildings(i32::from_le_bytes(count));
		let mut center_kept = false;
		for k in 0..self.building_count {
			read_record(&mut self.buildings, k as u32 as usize, |b| {
				b.read(file);
				if b.flags & Building::CENTER_OF_EMPIRE != 0 {
					if center_kept {
						b.flags &= !Building::CENTER_OF_EMPIRE;
					}
					center_kept = true;
				}
				if b.spaceship_part < -1 {
					b.spaceship_part = -1;
				}
			});
		}
		let version = Version::of(self);
		if version.unrounded_below(ADDED_IN) {
			civ3_core::process::debug_output(STR_BUILDINGS_ADDED_2_08);
			for b in self.buildings_read() {
				if b.small_wonder_flags & 1 != 0 {
					b.small_wonder_flags |= Building::REQUIRES_VICTORIOUS_ARMY;
				}
				if b.small_wonder_flags & 2 != 0 {
					b.small_wonder_flags |= Building::REQUIRES_VICTORIOUS_ARMY;
				}
				if b.small_wonder_flags & Building::BUILDS_LARGER_ARMIES != 0 {
					b.armies_required = 3;
				}
			}
		}
		if version.below(REMOVED_IN) {
			civ3_core::process::debug_output(STR_BUILDINGS_REMOVED_11_18);
			for b in self.buildings_read() {
				b.flags &= !Building::TAKES_SPECIAL_BOMBARD;
			}
		}
	}

	/// The records of the count, as far as the array has them: the resize
	/// stores a count it makes no array for where the allocation fails.
	fn buildings_read(&mut self) -> impl Iterator<Item = &mut Building> {
		let count = self.building_count.max(0) as usize;
		self.buildings
			.as_mut()
			.into_iter()
			.flat_map(move |records| records.iter_mut().take(count))
	}
}

/// building_civilopedia_kind(b): the kind of b's Civilopedia entry
/// (Civilopedia::Kind), which its links name: a great wonder's, a small
/// wonder's, or an improvement's.
pub fn civilopedia_kind(gs: &GameState, index: u32) -> u32 {
	let traits = crate::state::scenario::building(gs, index as i32).characteristics;
	if traits & Building::WONDER != 0 {
		return 0xa;
	}
	if traits & Building::SMALL_WONDER != 0 {
		0xb
	} else {
		5
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<Building>(
			0x110,
			&[
				("description", 0x004),
				("name", 0x044),
				("civilopedia", 0x064),
				("doubles_happiness_of", 0x084),
				("gain_in_every_city", 0x088),
				("gain_on_continent", 0x08c),
				("required_building", 0x090),
				("cost", 0x094),
				("culture", 0x098),
				("bombard_defence", 0x09c),
				("naval_bombard_defence", 0x0a0),
				("defence_bonus", 0x0a4),
				("naval_defence_bonus", 0x0a8),
				("maintenance", 0x0ac),
				("happy_all_cities", 0x0b0),
				("happy", 0x0b4),
				("unhappy_all_cities", 0x0b8),
				("unhappy", 0x0bc),
				("required_building_count", 0x0c0),
				("air_power", 0x0c4),
				("naval_power", 0x0c8),
				("pollution", 0x0cc),
				("production", 0x0d0),
				("required_government", 0x0d4),
				("spaceship_part", 0x0d8),
				("required_tech", 0x0dc),
				("obsolete_by", 0x0e0),
				("required_resources", 0x0e4),
				("flags", 0x0ec),
				("characteristics", 0x0f0),
				("small_wonder_flags", 0x0f4),
				("wonder_flags", 0x0f8),
				("armies_required", 0x0fc),
				("flavours", 0x100),
				("format", 0x104),
				("unit_produced", 0x108),
				("unit_frequency", 0x10c),
			],
		);
	}
}
