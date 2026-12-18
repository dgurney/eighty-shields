//! The readers of the map's sections, WCHR, WMAP, TILE and CONT, which the
//! loader calls for a scenario with a map. They read into the game's map,
//! whatever scenario the loader reads into, as the originals do, and give
//! each record to its reader, which is the map's, a tile's or a
//! landmass's.
//!
//! Each reads the tag and the count with `fread(&x, 4, 1, file)` into the
//! original's frame or its argument's slot, and calls below them.

use civ3_base::crt::CrtFile;

use crate::biq::reader::read_header;
use crate::biq::version::ScenarioVersionInfo;
use crate::map::{Civ3World, Continent, Tile};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

/// The version before which a tile's record is of the older format, which
/// its reader is told.
const TILE_FORMAT_BELOW: f32 = 12.0;

impl Scenario {
	/// WCHR: the world's settings reset to 1 and its size to 2 (a standard
	/// world [guess]), then the record read into them; its count, which
	/// nothing uses: the record is one. The tag goes to the argument's slot,
	/// the count to the frame.
	pub fn read_world_characteristics(gs: &mut GameState, file: &mut CrtFile) {
		read_header(file);
		let w = &mut gs.scenario.map.world;
		for f in [
			&mut w.aridity,
			&mut w.final_aridity,
			&mut w.chosen_barbarian_activity,
			&mut w.barbarian_activity,
			&mut w.landmass,
			&mut w.final_landmass,
			&mut w.ocean_coverage,
			&mut w.final_ocean_coverage,
			&mut w.temperature,
			&mut w.final_temperature,
			&mut w.age,
			&mut w.final_age,
		] {
			*f = 1;
		}
		w.world_size = 2;
		w.read_biq(file);
	}

	/// WMAP: the map's size, wrapping and the rest of the record reset, then
	/// read. As WCHR's, the tag to the argument's slot, the count to the
	/// frame.
	pub fn read_world_map(gs: &mut GameState, file: &mut CrtFile, has_options: bool) {
		read_header(file);
		let map = &mut gs.scenario.map;
		map.reset_biq();
		gs.map_options = map.read_biq(file, has_options);
	}

	/// TILE: the map's tiles allocated for the count, then each of the map's
	/// tiles (as many as the allocation leaves) reset to stage 0 and its
	/// record read, with the scenario's old format and whether its version
	/// is below 12.00, and then emptied of a city, a building, a unit and a
	/// territory, which the scenario's other sections give it. False where
	/// the count is none or more than the map's 16-bit count holds, differs
	/// from the map's dimensions (`check_dimensions`), the tiles are not
	/// allocated, or a record is not read. The tag goes to the frame, the
	/// count to the argument's slot.
	pub fn read_tiles(cx: &mut Cx<'_>, file: &mut CrtFile, check_dimensions: bool) -> bool {
		let count = read_header(file);
		// Allocation keeps only the low 16 bits of the section count.
		if count == 0 || count > u32::from(u16::MAX) {
			return false;
		}
		if check_dimensions && count != u32::from(cx.gs.scenario.map.tile_count_for_dimensions()) {
			return false;
		}
		if !Civ3World::set_num_tiles(cx, count) {
			return false;
		}
		let old_version =
			ScenarioVersionInfo::of(&cx.gs.scenario).unrounded_below(TILE_FORMAT_BELOW);
		let old_format = cx.gs.scenario.old_format != 0;
		for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
			let tile = cx.gs.scenario.map.tile(cx.gs, i);
			cx.gs.tiles[tile].set_version(0);
			if !Tile::read_biq(cx, tile, file, old_format, old_version) {
				return false;
			}
			let tile_data = &mut cx.gs.tiles[tile];
			tile_data.set_city_index(-1);
			tile_data.set_satellite_index(-1);
			tile_data.set_stack_index(-1);
			tile_data.set_territory(0);
		}
		true
	}

	/// CONT: the map's landmasses cleared (but its largest_sea, which the
	/// clear sets to -1, kept), then each record reset, read into a local
	/// landmass and added to the map, and the map told that they are all
	/// there. The local one, zeroed in the frame, is ended at the end.
	pub fn read_continents(gs: &mut GameState, file: &mut CrtFile) {
		let mut local = Continent::default();
		let count = read_header(file);
		let kept = gs.scenario.map.largest_sea;
		Civ3World::init_continents(gs);
		gs.scenario.map.largest_sea = kept;
		for _ in 0..count as i32 {
			local.reset(0);
			local.read_biq(file);
			Civ3World::add_continent(gs, &local);
		}
		Civ3World::create_continent_array(gs);
	}
}
