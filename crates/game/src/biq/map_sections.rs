//! The readers of the map's sections, WCHR, WMAP, TILE and CONT, which the
//! loader calls for a scenario with a map. They read into the game's map,
//! whatever scenario the loader reads into, as the originals do, and give
//! each record to its reader, which is the map's, a tile's or a
//! landmass's.
//!
//! Each reads the tag and the count with `fread(&x, 4, 1, file)` into the
//! original's frame or its argument's slot, and calls below them.

use civ3_base::crt::CrtFile;
use civ3_base::crt::streams::fread;

use crate::biq::version::Version;
use crate::map::{Continent, Map, Tile};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

/// The version before which a tile's record is of the older format, which
/// its reader is told.
const tile_format_below: f32 = 12.0;

/// The tag and the count, each into a dword that was 0: a file that ends
/// inside one leaves the bytes it lacks. The count.
fn read_header(file: &mut CrtFile) -> u32 {
	let mut tag = [0u8; 4];
	let mut count = [0u8; 4];
	fread(&mut tag, 4, 1, file);
	fread(&mut count, 4, 1, file);
	u32::from_le_bytes(count)
}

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
	pub fn read_world_map(gs: &mut GameState, file: &mut CrtFile) {
		read_header(file);
		let map = &mut gs.scenario.map;
		map.reset_biq();
		map.read_biq(file);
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
		if Map::allocate_tiles(cx, count) == 0 {
			return false;
		}
		let mut i = 0;
		while i < i32::from(cx.gs.scenario.map.tile_count) {
			let tile = cx.gs.scenario.map.tile(cx.gs, i);
			cx.gs.tiles[tile].set_stage(0);
			let old_version = Version::of(&cx.gs.scenario).unrounded_below(tile_format_below);
			let old_format = i32::from(cx.gs.scenario.old_format);
			if Tile::read_biq(cx, tile, file, old_format, old_version) != 0 {
				return false;
			}
			let t = &mut cx.gs.tiles[tile];
			t.set_city(-1);
			t.set_building(-1);
			t.set_unit(-1);
			t.set_territory(0);
			i += 1;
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
		Map::clear_continents(gs);
		gs.scenario.map.largest_sea = kept;
		for _ in 0..count as i32 {
			local.reset(0);
			local.read_biq(file);
			Map::add_continent(gs, &local);
		}
		Map::finish_continents(gs);
	}
}
