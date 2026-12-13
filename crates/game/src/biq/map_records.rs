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
use crate::map::{Civ3World, Continent, Tile, TileRef, WorldCharacteristics};
use crate::state::{Cx, GameState};

impl WorldCharacteristics {
	/// The world's settings and size (map+4).
	pub fn write_biq(&self, file: &mut CrtFile) {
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
		r.finish();
	}

	/// Its 13 fields, as far as the record holds them. The length is in the
	/// argument's slot, and the calls below the two saved registers.
	pub fn read_biq(&mut self, file: &mut CrtFile) {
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
		r.finish();
	}
}

impl Continent {
	/// A landmass.
	pub fn write_biq(&self, file: &mut CrtFile) {
		let mut w = RecordWriter::new(file);
		w.one_field(&self.is_land);
		w.one_field(&self.tile_count);
		w.finish();
	}
}

impl Tile {
	/// A tile's BIQ record, its version set to Tile::current_version first:
	/// its city, building and territory too, which the TILE section's reader
	/// clears on load. The BIQ omits the unit ID and the padding after
	/// the territory and version bytes.
	pub fn write_biq(&mut self, file: &mut CrtFile) {
		self.version = Tile::CURRENT_VERSION;
		let mut w = RecordWriter::new(file);
		w.one_field(&self.rivers);
		w.one_field(&self.territory);
		w.one_field(&self.resource);
		w.one_field(&self.art_vert);
		w.one_field(&self.old_flags);
		w.one_field(&self.barbarian_camp_id);
		w.one_field(&self.city_index);
		w.one_field(&self.satellite_index);
		w.one_field(&self.continent);
		w.one_field(&self.version);
		w.one_field(&self.victory_location);
		w.one_field(&self.ruins);
		w.one_field(&self.flags);
		w.one_field(&self.volcano_state);
		w.finish();
	}

	/// The tile reset to ocean and its record read, as far as the record
	/// holds it; its version 2 where the record has none or the scenario's
	/// is below 12.00 (`old_version`), then the record upgraded from it (with
	/// `old_format`) and the version made current. A terrain past the
	/// scenario's terrains (or past any terrain where the scenario has none
	/// yet: a map-only BIQ can load its tiles before it inherits the default
	/// TERR records) puts back the reset's terrain and fails, as does a seek
	/// past the record that fails. The length is in the file argument's
	/// slot, the calls below three saved registers.
	pub fn read_biq(
		cx: &mut Cx<'_>,
		tile: TileRef,
		file: &mut CrtFile,
		old_format: bool,
		old_version: bool,
	) -> bool {
		// The reset's type: ocean.
		const OCEAN: i32 = 0xd;
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		Tile::reset(cx, tile, OCEAN);
		let t = &mut cx.gs.tiles[tile];
		let reset_terrain = t.flags[Tile::TERRAIN];
		let _ = r.field_of(&mut t.rivers) && r.field_of(&mut t.territory);
		let _ = r.field_of(&mut t.resource)
			&& r.field_of(&mut t.art_vert)
			&& r.field_of(&mut t.old_flags);
		let _ = r.field_of(&mut t.barbarian_camp_id)
			&& r.field_of(&mut t.city_index)
			&& r.field_of(&mut t.satellite_index)
			&& r.field_of(&mut t.continent);
		if !r.field_of(&mut t.version) || old_version {
			t.version = 2;
		}
		r.field_of(&mut t.victory_location);
		r.field_of(&mut t.ruins);
		r.field_of(&mut t.flags);
		r.field_of(&mut t.volcano_state);
		Tile::convert_old_bit_data(cx, tile, old_format);
		let terrain_count = cx.gs.scenario.terrain_count;
		let t = &mut cx.gs.tiles[tile];
		let bound = if terrain_count == 0 {
			Tile::ANY
		} else {
			terrain_count
		};
		if !t.has_valid_terrain(bound) {
			t.flags[Tile::TERRAIN] = reset_terrain;
			return false;
		}
		t.version = Tile::CURRENT_VERSION;
		r.finish() == 0
	}
}

impl Civ3World {
	/// The map's resources' count, as the map's lookup gives the game's GOOD
	/// count, its counts of each where it has both, and its fields from 0x150
	/// to the wrap flags. The count comes from the map's virtual lookup
	/// (Civ3World::scenario_record_slot), as the original asks it: the map's method
	/// hands it to the game's scenario's accessor, which for GOOD and an
	/// index of -1 gives resource_count. The counts are written where the
	/// count is not 0 and the map has them, count * 4 bytes whatever their
	/// block holds (as much of them as the block has); the reader allocates
	/// them for the count it reads.
	pub fn write_biq(gs: &GameState, file: &mut CrtFile) {
		// The count is in the frame's dword below the entry, which fwrite
		// reads, and the calls below it.
		let mut w = RecordWriter::new(file);
		let lookup = gs.scenario.map.capture_scenario_record();
		let count = lookup.call(gs, Resource::TAG, -1, None);
		w.one_field(&count);
		let map = &gs.scenario.map;
		if count != 0
			&& let Some(counts) = &map.resource_counts
		{
			let k = (count as usize).min(counts.len());
			w.items(&counts[..k]);
		}
		w.one_field(&map.largest_sea);
		w.one_field(&map.height);
		w.one_field(&map.civ_distance);
		w.one_field(&map.civ_count);
		w.one_field(&map.tile_count_sqrt);
		w.one_field(&map.reserved_map_word);
		w.one_field(&map.width);
		w.one_field(&map.start_locations);
		w.one_field(&map.seed);
		w.one_field(&map.wrap_flags);
		w.finish();
	}

	/// WMAP defaults to a 100-by-100 world with horizontal wrapping and polar icecaps.
	pub fn reset_biq(&mut self) {
		self.width = 100;
		self.height = 100;
		self.civ_distance = 1;
		self.civ_count = 8;
		self.wrap_flags = Civ3World::DEFAULT_WRAP_FLAGS;
		self.reserved_map_word = 0;
		self.seed = 0;
		self.start_locations.fill(-1);
	}

	/// The resources' count, the counts made anew of it (zeros) and read,
	/// the fields from 0x150 to the width, the start locations and the seed
	/// and wrap flags, as far as the record holds them. The length is in the
	/// argument's slot and the count in the frame's dword below the entry,
	/// which the original's push of ecx sets to the map's address
	/// (0x005f41b0): where the file ends inside the count, its bytes the file
	/// lacks are the address's. The calls are below five saved dwords.
	pub fn read_biq(&mut self, file: &mut CrtFile) {
		let mut count: u32 = globals::MAP;
		let mut r = RecordReader::new(file, 0);
		r.read_length();
		if r.field_of(&mut count) {
			self.resource_counts = if count != 0 {
				new_block(count, 0)
			} else {
				None
			};
		}
		if count != 0
			&& r.left() >= count.wrapping_mul(4)
			&& let Some(counts) = self.resource_counts.as_mut()
		{
			let k = (count as usize).min(counts.len());
			r.read_items(&mut counts[..k]);
		}
		let _ = r.field_of(&mut self.largest_sea)
			&& r.field_of(&mut self.height)
			&& r.field_of(&mut self.civ_distance)
			&& r.field_of(&mut self.civ_count)
			&& r.field_of(&mut self.tile_count_sqrt)
			&& r.field_of(&mut self.reserved_map_word)
			&& r.field_of(&mut self.width);
		r.field_of(&mut self.start_locations);
		let _ = r.field_of(&mut self.seed) && r.field_of(&mut self.wrap_flags);
		r.finish();
	}
}
