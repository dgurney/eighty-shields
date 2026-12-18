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

/// BIQ 13.02 appends an options word to WMAP, after the wrap flags.
pub const MAP_OPTIONS_VERSION: (u32, u32) = (13, 2);
pub const RANDOMIZE_RESOURCES: u32 = 1;

impl WorldCharacteristics {
	/// The world's settings and size (map+4).
	pub fn write_biq(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.aridity);
		writer.one_field(&self.final_aridity);
		writer.one_field(&self.chosen_barbarian_activity);
		writer.one_field(&self.barbarian_activity);
		writer.one_field(&self.landmass);
		writer.one_field(&self.final_landmass);
		writer.one_field(&self.ocean_coverage);
		writer.one_field(&self.final_ocean_coverage);
		writer.one_field(&self.temperature);
		writer.one_field(&self.final_temperature);
		writer.one_field(&self.age);
		writer.one_field(&self.final_age);
		writer.one_field(&self.world_size);
		writer.finish();
	}

	/// Its 13 fields, as far as the record holds them. The length is in the
	/// argument's slot, and the calls below the two saved registers.
	pub fn read_biq(&mut self, file: &mut CrtFile) {
		let mut reader = RecordReader::new(file, 0);
		reader.read_length();
		let _ = reader.field_of(&mut self.aridity)
			&& reader.field_of(&mut self.final_aridity)
			&& reader.field_of(&mut self.chosen_barbarian_activity)
			&& reader.field_of(&mut self.barbarian_activity)
			&& reader.field_of(&mut self.landmass)
			&& reader.field_of(&mut self.final_landmass)
			&& reader.field_of(&mut self.ocean_coverage)
			&& reader.field_of(&mut self.final_ocean_coverage)
			&& reader.field_of(&mut self.temperature)
			&& reader.field_of(&mut self.final_temperature)
			&& reader.field_of(&mut self.age)
			&& reader.field_of(&mut self.final_age)
			&& reader.field_of(&mut self.world_size);
		reader.finish();
	}
}

impl Continent {
	/// A landmass.
	pub fn write_biq(&self, file: &mut CrtFile) {
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.is_land);
		writer.one_field(&self.tile_count);
		writer.finish();
	}
}

impl Tile {
	/// A tile's BIQ record, its version set to Tile::current_version first:
	/// its city, building and territory too, which the TILE section's reader
	/// clears on load. The BIQ omits the unit ID and the padding after
	/// the territory and version bytes.
	pub fn write_biq(&mut self, file: &mut CrtFile) {
		self.version = Tile::CURRENT_VERSION;
		let mut writer = RecordWriter::new(file);
		writer.one_field(&self.rivers);
		writer.one_field(&self.territory);
		writer.one_field(&self.resource);
		writer.one_field(&self.art_vert);
		writer.one_field(&self.old_flags);
		writer.one_field(&self.barbarian_camp_id);
		writer.one_field(&self.city_index);
		writer.one_field(&self.satellite_index);
		writer.one_field(&self.continent);
		writer.one_field(&self.version);
		writer.one_field(&self.victory_location);
		writer.one_field(&self.ruins);
		writer.one_field(&self.flags);
		writer.one_field(&self.volcano_state);
		writer.finish();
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
		let mut reader = RecordReader::new(file, 0);
		reader.read_length();
		Tile::reset(cx, tile, OCEAN);
		let tile_data = &mut cx.gs.tiles[tile];
		let reset_terrain = tile_data.flags[Tile::TERRAIN];
		let _ = reader.field_of(&mut tile_data.rivers) && reader.field_of(&mut tile_data.territory);
		let _ = reader.field_of(&mut tile_data.resource)
			&& reader.field_of(&mut tile_data.art_vert)
			&& reader.field_of(&mut tile_data.old_flags);
		let _ = reader.field_of(&mut tile_data.barbarian_camp_id)
			&& reader.field_of(&mut tile_data.city_index)
			&& reader.field_of(&mut tile_data.satellite_index)
			&& reader.field_of(&mut tile_data.continent);
		if !reader.field_of(&mut tile_data.version) || old_version {
			tile_data.version = 2;
		}
		reader.field_of(&mut tile_data.victory_location);
		reader.field_of(&mut tile_data.ruins);
		reader.field_of(&mut tile_data.flags);
		reader.field_of(&mut tile_data.volcano_state);
		Tile::convert_old_bit_data(cx, tile, old_format);
		let terrain_count = cx.gs.scenario.terrain_count;
		let tile_data = &mut cx.gs.tiles[tile];
		let bound = if terrain_count == 0 {
			Tile::ANY
		} else {
			terrain_count
		};
		if !tile_data.has_valid_terrain(bound) {
			tile_data.flags[Tile::TERRAIN] = reset_terrain;
			return false;
		}
		tile_data.version = Tile::CURRENT_VERSION;
		reader.finish() == 0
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
		let mut writer = RecordWriter::new(file);
		let lookup = gs.scenario.map.capture_scenario_record();
		let count = lookup.call(gs, Resource::TAG, -1, None);
		writer.one_field(&count);
		let map = &gs.scenario.map;
		if count != 0
			&& let Some(counts) = &map.resource_counts
		{
			let k = (count as usize).min(counts.len());
			writer.items(&counts[..k]);
		}
		writer.one_field(&map.largest_sea);
		writer.one_field(&map.height);
		writer.one_field(&map.civ_distance);
		writer.one_field(&map.civ_count);
		writer.one_field(&map.tile_count_sqrt);
		writer.one_field(&map.reserved_map_word);
		writer.one_field(&map.width);
		writer.one_field(&map.start_locations);
		writer.one_field(&map.seed);
		writer.one_field(&map.wrap_flags);
		if gs.map_options != 0 {
			writer.one_field(&gs.map_options);
		}
		writer.finish();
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
	pub fn read_biq(&mut self, file: &mut CrtFile, has_options: bool) -> u32 {
		let mut count: u32 = globals::MAP;
		let mut reader = RecordReader::new(file, 0);
		reader.read_length();
		if reader.field_of(&mut count) {
			self.resource_counts = if count != 0 {
				new_block(count, 0)
			} else {
				None
			};
		}
		if count != 0
			&& reader.left() >= count.wrapping_mul(4)
			&& let Some(counts) = self.resource_counts.as_mut()
		{
			let k = (count as usize).min(counts.len());
			reader.read_items(&mut counts[..k]);
		}
		let _ = reader.field_of(&mut self.largest_sea)
			&& reader.field_of(&mut self.height)
			&& reader.field_of(&mut self.civ_distance)
			&& reader.field_of(&mut self.civ_count)
			&& reader.field_of(&mut self.tile_count_sqrt)
			&& reader.field_of(&mut self.reserved_map_word)
			&& reader.field_of(&mut self.width);
		reader.field_of(&mut self.start_locations);
		let _ = reader.field_of(&mut self.seed) && reader.field_of(&mut self.wrap_flags);
		let mut options = 0;
		if has_options {
			reader.field_of(&mut options);
		}
		reader.finish();
		options
	}
}
