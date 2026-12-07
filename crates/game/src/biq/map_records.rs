//! The writes of the map's records, WCHR, WMAP, TILE and CONT, which the
//! map's section writers call on the game's map: the record's length, its
//! fields in their reader's order and sizes and the length again at its
//! place (writer.rs). No caller in the game writes the map's sections: the
//! save's and the network transfer's masks leave them out. And the readers
//! of the first three (reader.rs), which the scenario's section readers
//! call; CONT's is Continent::read_biq (`crate::map::continents`).

use civ3_base::crt::CrtFile;
use civ3_base::symbols::globals;

use crate::biq::reader::RecordReader;
use crate::biq::records::new_block;
use crate::biq::resource::Resource;
use crate::biq::writer::RecordWriter;
use crate::map::{Continent, Map, Tile, TileRef, WorldCharacteristics};
use crate::state::{Cx, GameState};

impl WorldCharacteristics {
	/// The world's settings and size (map+4). Returns fseek's result.
	pub fn write_biq(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordWriter::new(file);
		r.one_field(&self.aridity);
		r.one_field(&self.final_aridity);
		r.one_field(&self.chosen_barbarian_activity);
		r.one_field(&self.barbarian_activity);
		r.one_field(&self.landmass);
		r.one_field(&self.final_landmass);
		r.one_field(&self.ocean_coverage);
		r.one_field(&self.final_ocean_coverage);
		r.one_field(&self.temperature);
		r.one_field(&self.final_temperature);
		r.one_field(&self.age);
		r.one_field(&self.final_age);
		r.one_field(&self.world_size);
		r.finish()
	}

	/// Its 13 fields, as far as the record holds them. The length is in the
	/// argument's slot, and the calls below the two saved registers.
	pub fn read_biq(&mut self, file: &mut CrtFile) -> i32 {
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		let _ = r.field_of(&mut self.aridity)
			&& r.field_of(&mut self.final_aridity)
			&& r.field_of(&mut self.chosen_barbarian_activity)
			&& r.field_of(&mut self.barbarian_activity)
			&& r.field_of(&mut self.landmass)
			&& r.field_of(&mut self.final_landmass)
			&& r.field_of(&mut self.ocean_coverage)
			&& r.field_of(&mut self.final_ocean_coverage)
			&& r.field_of(&mut self.temperature)
			&& r.field_of(&mut self.final_temperature)
			&& r.field_of(&mut self.age)
			&& r.field_of(&mut self.final_age)
			&& r.field_of(&mut self.world_size);
		r.finish() as i32
	}
}

impl Continent {
	/// A landmass. Returns fseek's result.
	pub fn write_biq(&mut self, file: &mut CrtFile) -> i32 {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.is_land);
		w.one_field(&self.tile_count);
		w.finish()
	}
}

impl Tile {
	/// A tile's BIQ record, its version set to Tile::current_version first:
	/// its city, building and territory too, which the TILE section's reader
	/// clears after reading the record; not its unit (0x0c), unknown_06 or
	/// unknown_21, which the record does not hold. Returns fseek's result.
	pub fn write_biq(&mut self, file: &mut CrtFile) -> i32 {
		self.version = Tile::CURRENT_VERSION;
		let mut w = RecordWriter::new(file);
		w.one_field(&self.rivers);
		w.one_field(&self.territory);
		w.one_field(&self.resource);
		w.one_field(&self.art);
		w.one_field(&self.old_flags);
		w.one_field(&self.barbarian_tribe);
		w.one_field(&self.city);
		w.one_field(&self.building);
		w.one_field(&self.landmass);
		w.one_field(&self.version);
		w.one_field(&self.victory_location);
		w.one_field(&self.unknown_24);
		w.one_field(&self.flags);
		w.one_field(&self.unknown_34);
		w.finish()
	}

	/// The tile reset to ocean and its record read, as far as the record
	/// holds it; its version 2 where the record has none or the scenario's
	/// is below 12.00 (`old_version`), then the record upgraded from it (with
	/// `old_format`) and the version made current. A terrain past the
	/// scenario's terrains (or past any terrain where the scenario has none
	/// yet: a map-only BIQ can load its tiles before it inherits the default
	/// TERR records) puts back the reset's terrain and gives -1. The length
	/// is in the file argument's slot, the calls below three saved
	/// registers. Returns fseek's result.
	pub fn read_biq(
		cx: &mut Cx<'_>,
		tile: TileRef,
		file: &mut CrtFile,
		old_format: i32,
		old_version: bool,
	) -> i32 {
		// The reset's type: ocean.
		const OCEAN: i32 = 0xd;
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		Tile::reset(cx, tile, OCEAN);
		let t = &mut cx.gs.tiles[tile];
		let reset_terrain = t.flags[Tile::TERRAIN];
		let _ = r.field_of(&mut t.rivers) && r.field_of(&mut t.territory);
		let _ =
			r.field_of(&mut t.resource) && r.field_of(&mut t.art) && r.field_of(&mut t.old_flags);
		let _ = r.field_of(&mut t.barbarian_tribe)
			&& r.field_of(&mut t.city)
			&& r.field_of(&mut t.building)
			&& r.field_of(&mut t.landmass);
		if !r.field_of(&mut t.version) || old_version {
			t.version = 2;
		}
		r.field_of(&mut t.victory_location);
		r.field_of(&mut t.unknown_24);
		r.field_of(&mut t.flags);
		r.field_of(&mut t.unknown_34);
		Tile::upgrade(cx, tile, old_format != 0);
		let terrain_count = cx.gs.scenario.terrain_count;
		let t = &mut cx.gs.tiles[tile];
		let bound = if terrain_count == 0 {
			Tile::ANY
		} else {
			terrain_count
		};
		if !t.has_valid_terrain(bound) {
			t.flags[Tile::TERRAIN] = reset_terrain;
			return -1;
		}
		t.version = Tile::CURRENT_VERSION;
		r.finish() as i32
	}
}

impl Map {
	/// The map's resources' count, as the map's lookup gives the game's GOOD
	/// count, its counts of each where it has both, and its fields from 0x150
	/// to the wrap flags. The count comes from the map's virtual lookup
	/// (Map::scenario_record_slot), as the original asks it: the map's method
	/// hands it to the game's scenario's accessor, which for GOOD and an
	/// index of -1 gives resource_count. The counts are written where the
	/// count is not 0 and the map has them, count * 4 bytes whatever their
	/// block holds (as much of them as the block has); the reader allocates
	/// them for the count it reads. Returns fseek's result.
	pub fn write_biq(gs: &mut GameState, file: &mut CrtFile) -> i32 {
		// The count is in the frame's dword below the entry, which fwrite
		// reads, and the calls below it.
		let mut w = RecordWriter::new(file);
		let lookup = gs.scenario.map.capture_scenario_record();
		let count = lookup.call(gs, Resource::TAG, -1, None);
		w.one_field(&count);
		let map = &gs.scenario.map;
		let n = count;
		if n != 0 {
			if let Some(counts) = &map.resource_counts {
				let k = (n as usize).min(counts.len());
				w.items(&counts[..k]);
			}
		}
		w.one_field(&map.largest_sea);
		w.one_field(&map.height);
		w.one_field(&map.civ_distance);
		w.one_field(&map.civ_count);
		w.one_field(&map.unknown_160);
		w.one_field(&map.unknown_164);
		w.one_field(&map.width);
		w.one_field(&map.start_locations);
		w.one_field(&map.seed);
		w.one_field(&map.wrap_flags);
		w.finish()
	}

	/// Its fields as WMAP's reset leaves them: 100 by 100, the players'
	/// distance 1 and count 8, wrapping both ways with flag 4 (5), no seed or
	/// unknown_164, and no start locations.
	pub fn reset_biq(&mut self) {
		self.width = 100;
		self.height = 100;
		self.civ_distance = 1;
		self.civ_count = 8;
		self.wrap_flags = 5;
		self.unknown_164 = 0;
		self.seed = 0;
		for location in &mut self.start_locations {
			*location = -1;
		}
	}

	/// The resources' count, the counts made anew of it (zeros) and read,
	/// the fields from 0x150 to the width, the start locations and the seed
	/// and wrap flags, as far as the record holds them. The length is in the
	/// argument's slot and the count in the frame's dword below the entry,
	/// which the original's push of ecx sets to the map's address
	/// (0x005f41b0): where the file ends inside the count, its bytes the file
	/// lacks are the address's. The calls are below five saved dwords.
	pub fn read_biq(&mut self, file: &mut CrtFile) -> i32 {
		let mut count: u32 = globals::MAP;
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		if r.field_of(&mut count) {
			let n = count;
			self.resource_counts = None;
			if n != 0 {
				self.resource_counts = new_block(n, 0);
			}
		}
		let n = count;
		if n != 0 && r.left() >= n.wrapping_mul(4) {
			if let Some(counts) = self.resource_counts.as_mut() {
				let k = (n as usize).min(counts.len());
				r.read_items(&mut counts[..k]);
			}
		}
		let _ = r.field_of(&mut self.largest_sea)
			&& r.field_of(&mut self.height)
			&& r.field_of(&mut self.civ_distance)
			&& r.field_of(&mut self.civ_count)
			&& r.field_of(&mut self.unknown_160)
			&& r.field_of(&mut self.unknown_164)
			&& r.field_of(&mut self.width);
		r.field_of(&mut self.start_locations);
		let _ = r.field_of(&mut self.seed) && r.field_of(&mut self.wrap_flags);
		r.finish() as i32
	}
}
