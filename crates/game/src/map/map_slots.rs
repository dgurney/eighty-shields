//! The map's vtable's small slots and those of its base (0x006707d0) that the
//! map keeps: its tiles' allocation, making and freeing, its count of each
//! resource, the generation's preparation, and the slots that only pass a
//! call on.

use civ3_engine::graphics::drawing_helpers::integer_square_root;

use crate::game::Game;
use crate::map::{Civ3World, Tile, TileRef};
use crate::path_manager::PathManager;
use crate::state::{Cx, GameState};

/// The FOURCC of the GOOD section, which the record lookup takes.
const GOOD_TAG: u32 = 0x444f_4f47;
/// The terrain that the allocation resets the tiles it keeps to.
const OCEAN: i32 = Tile::OCEAN;
/// A city site's test as the map asks it: of no player, fussy, no details.
const NO_PLAYER: i32 = -1;

impl Civ3World {
	/// The counts made anew, one per GOOD record, of the tiles' resources
	/// that are below the count; the original clears the new array twice. A
	/// resource below -1 counts nowhere, where the original's count is
	/// written before the array.
	pub fn alloc_resource_counts(gs: &mut GameState) {
		let goods = Civ3World::record_count(gs, GOOD_TAG);
		let map = &mut gs.scenario.map;
		map.resource_counts = (goods != 0).then(|| vec![0; goods as usize]);
		for i in 0..u32::from(map.tile_count) {
			let t = map.tile_unchecked(i as i32);
			let r = gs.tiles[t].resource();
			if r != -1
				&& r < goods as i32
				&& let Some(count) = map
					.resource_counts
					.as_mut()
					.and_then(|counts| counts.get_mut(r as usize))
			{
				*count += 1;
			}
		}
	}

	/// The map's tiles made for `count` (map_allocate_tiles), or reset to ocean
	/// where it has as many. The tiles kept and reset to ocean where the count
	/// is the map's; else the old ones freed and `count` new ones made by slot
	/// 0x4c. The engine truncates the count to 16 bits before taking its
	/// square root. A count of 0 frees the tiles and answers false.
	pub fn set_num_tiles(cx: &mut Cx<'_>, count: u32) -> bool {
		let n = count as u16;
		if n == cx.gs.scenario.map.tile_count {
			for i in 0..u32::from(cx.gs.scenario.map.tile_count) {
				let t = cx.gs.scenario.map.tile_unchecked(i as i32);
				Tile::reset(cx, t, OCEAN);
			}
			return true;
		}
		Civ3World::delete_tiles(cx);
		let gs = &mut *cx.gs;
		gs.scenario.map.tile_count = n;
		gs.scenario.map.tile_count_sqrt = integer_square_root(i32::from(n)) as i32;
		if gs.scenario.map.tile_count == 0 {
			return false;
		}
		let tiles = Civ3World::init_tile_memory(gs);
		gs.scenario.map.tiles = Some(tiles);
		true
	}

	/// The tiles made for the map's width and height: half the width times
	/// the height, halved towards zero. Whether they were made.
	pub fn set_num_tiles_for_dimensions(cx: &mut Cx<'_>) -> bool {
		let map = &cx.gs.scenario.map;
		let area = map.height * map.width;
		Civ3World::set_num_tiles(cx, (area / 2) as u32)
	}

	/// Zero if the dimensions cannot describe a map with a 16-bit tile count.
	pub fn tile_count_for_dimensions(&self) -> u16 {
		if self.width <= 0 || self.height <= 0 || self.width & 1 != 0 {
			return 0;
		}
		let count = i64::from(self.width / 2) * i64::from(self.height);
		if count > i64::from(u16::MAX) {
			return 0;
		}
		count as u16
	}

	/// Each tile deleted through its vtable, then the table; no tiles either
	/// way.
	pub fn delete_tiles(cx: &mut Cx<'_>) {
		if let Some(tiles) = cx.gs.scenario.map.tiles.clone() {
			let count = usize::from(cx.gs.scenario.map.tile_count);
			for &t in tiles.iter().take(count) {
				Tile::delete(cx, t, true);
			}
			cx.gs.scenario.map.tiles = None;
		}
		cx.gs.scenario.map.tile_count = 0;
	}

	/// The base's: a tile's base for each of the map's places.
	pub fn base_init_tile_memory(gs: &mut GameState) -> Vec<TileRef> {
		(0..gs.scenario.map.tile_count)
			.map(|_| {
				let made = gs.tiles.insert(Tile::default());
				Tile::construct_base(gs, made);
				made
			})
			.collect()
	}

	/// Allocate tile and resource storage. Generated maps wrap east to west
	/// and show icecaps at the poles.
	pub fn base_init_world(cx: &mut Cx<'_>) -> bool {
		let goods = Civ3World::record_count(cx.gs, GOOD_TAG);
		cx.gs.scenario.map.resource_counts = (goods != 0).then(|| vec![0; goods as usize]);
		let made = Civ3World::set_num_tiles_for_dimensions(cx);
		cx.gs.scenario.map.wrap_flags = Civ3World::DEFAULT_WRAP_FLAGS;
		made
	}

	pub fn starting_location_site_value(gs: &mut GameState, x: i32, y: i32) -> i32 {
		Game::ai_site_value(gs, x, y, NO_PLAYER, true, None)
	}

	/// The count of the map's landmasses, compared signed by the original's
	/// callers: the stored count, or while the list is being built, its last
	/// less its free slots, plus one.
	pub fn continent_count(&self) -> i32 {
		let n = self.stored_continent_count;
		if n != 0 {
			return i32::from(n);
		}
		self.landmasses.last - self.landmasses.free_count + 1
	}

	/// A tile constructed for each of the map's places.
	pub fn init_tile_memory(gs: &mut GameState) -> Vec<TileRef> {
		(0..gs.scenario.map.tile_count)
			.map(|_| {
				let made = gs.tiles.insert(Tile::default());
				Tile::construct(gs, made);
				made
			})
			.collect()
	}

	/// The map made ready for a new generation; whether its tiles were made.
	pub fn init_world(cx: &mut Cx<'_>) -> bool {
		// Generated maps and WRLD loads replace any scenario preview.
		cx.gs.map_options = 0;
		let ok = Civ3World::base_init_world(cx);
		PathManager::init(cx.gs);
		ok
	}

	/// A step of the progress dialog.
	pub fn on_progress_change(cx: &mut Cx<'_>) {
		cx.ui.progress(cx.gs, cx.es, 1, &[]);
	}

	pub fn resource_count(&self, resource: i32) -> i32 {
		match &self.resource_counts {
			Some(counts) => counts[resource as usize],
			None => civ3_core::log::fatal(format_args!(
				"the map's resource counts read before they are made"
			)),
		}
	}

	/// The game's scenario's record accessor, whatever map it is called on; for
	/// an index of -1, the section's count, out left alone.
	pub fn query_scenario_data(
		gs: &GameState,
		tag: u32,
		index: i32,
		out: Option<&mut Option<i32>>,
	) -> u32 {
		gs.scenario.query_scenario_data(tag, index, out) as u32
	}

	/// The index in its section of the scenario's record of a tag's `index`,
	/// none past the section's count (the map's lookup, slot 0x8c).
	pub fn record_index(gs: &GameState, tag: u32, index: i32) -> Option<i32> {
		let mut found = None;
		Civ3World::query_scenario_data(gs, tag, index, Some(&mut found));
		found
	}

	/// The count of a tag's section (the map's lookup of index -1).
	pub fn record_count(gs: &GameState, tag: u32) -> u32 {
		Civ3World::query_scenario_data(gs, tag, -1, None)
	}

	pub fn set_resource_count(&mut self, resource: i32, count: i32) {
		match &mut self.resource_counts {
			Some(counts) => counts[resource as usize] = count,
			None => civ3_core::log::fatal(format_args!(
				"the map's resource counts written before they are made"
			)),
		}
	}

	/// The map is shown zoomed out [guess], which halves a tile's size on the
	/// screen.
	pub fn is_zoomed(&self, gs: &GameState) -> bool {
		gs.scenario.map_zoomed != 0
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn tile_counts_of_dimensions() {
		let map = |width, height| Civ3World {
			width,
			height,
			..Civ3World::default()
		};
		assert_eq!(map(100, 100).tile_count_for_dimensions(), 5000);
		assert_eq!(map(101, 100).tile_count_for_dimensions(), 0);
		assert_eq!(map(0, 100).tile_count_for_dimensions(), 0);
		assert_eq!(map(1000, 1000).tile_count_for_dimensions(), 0);
	}

	#[test]
	fn landmass_count_while_the_list_is_built() {
		let mut map = Civ3World::default();
		map.landmasses.last = 4;
		map.landmasses.free_count = 2;
		assert_eq!(map.continent_count(), 3);
		map.stored_continent_count = 7;
		assert_eq!(map.continent_count(), 7);
		map.stored_continent_count = 0;
		map.landmasses.last = -1;
		map.landmasses.free_count = 0;
		assert_eq!(map.continent_count(), 0);
	}
}
