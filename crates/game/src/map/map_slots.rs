//! The map's vtable's small slots and those of its base (0x006707d0) that the
//! map keeps: its tiles' allocation, making and freeing, its count of each
//! resource, the generation's preparation, and the slots that only pass a
//! call on.

use civ3_engine::graphics::drawing_helpers::integer_square_root;

use crate::game::Game;
use crate::map::{Map, Tile, TileRef};
use crate::state::{Cx, GameState};
use crate::trade_net::TradeNet;

/// The FOURCC of the GOOD section, which the record lookup takes.
const good_tag: u32 = 0x444f_4f47;
/// The terrain that the allocation resets the tiles it keeps to.
const ocean: i32 = Tile::ocean;
/// A city site's test as the map asks it: of no player, fussy, no details.
const no_player: i32 = -1;

impl Map {
	/// The counts made anew, one per GOOD record, of the tiles' resources
	/// that are below the count; the original clears the new array twice. A
	/// resource below -1 counts nowhere, where the original's count is
	/// written before the array.
	pub fn alloc_resource_counts(gs: &mut GameState) {
		let goods = Map::scenario_record(gs, good_tag, -1, None);
		let map = &mut gs.scenario.map;
		map.resource_counts = None;
		if goods != 0 {
			map.resource_counts = Some(vec![0; goods as usize]);
		}
		for i in 0..u32::from(map.tile_count) {
			let t = map.tile_unchecked(i as i32);
			let r = gs.tiles[t].get_resource();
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
	/// 0x4c, all freed again where that fails. The count is kept to 16 bits,
	/// and the map's unknown_160 is its square root. A count of 0 frees the
	/// tiles and answers false.
	pub fn allocate_tiles(cx: &mut Cx<'_>, count: u32) -> u32 {
		let n = count as u16;
		if n == cx.gs.scenario.map.tile_count {
			for i in 0..u32::from(cx.gs.scenario.map.tile_count) {
				let t = cx.gs.scenario.map.tile_unchecked(i as i32);
				Tile::reset(cx, t, ocean);
			}
			return 1;
		}
		Map::free_tiles(cx);
		let gs = &mut *cx.gs;
		gs.scenario.map.tile_count = n;
		gs.scenario.map.unknown_160 = integer_square_root(i32::from(n)) as i32;
		if gs.scenario.map.tile_count == 0 {
			return 0;
		}
		let mut tiles = vec![gs.dummy_tile; usize::from(n)];
		let made = Map::make_tiles(gs, &mut tiles) != 0;
		gs.scenario.map.tiles = Some(tiles);
		if !made {
			Map::free_tiles(cx);
		}
		u32::from(made)
	}

	/// The tiles made for the map's width and height (0x005dc190 forwards the
	/// whole result): half the width times the height, halved towards zero.
	pub fn allocate_tiles_for_size(cx: &mut Cx<'_>) -> u32 {
		let map = &cx.gs.scenario.map;
		let area = (map.height as u32).wrapping_mul(map.width as u32) as i32;
		Map::allocate_tiles(cx, (area / 2) as u32)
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
	pub fn free_tiles(cx: &mut Cx<'_>) {
		if let Some(tiles) = cx.gs.scenario.map.tiles.clone() {
			let count = usize::from(cx.gs.scenario.map.tile_count);
			for &t in tiles.iter().take(count) {
				Tile::scalar_deleting_destructor(cx, t, 1);
			}
			cx.gs.scenario.map.tiles = None;
		}
		cx.gs.scenario.map.tile_count = 0;
	}

	/// The base's: a tile's base in each place. 1 for all made, else 0.
	pub fn base_make_tiles(gs: &mut GameState, tiles: &mut Vec<TileRef>) -> u8 {
		let count = usize::from(gs.scenario.map.tile_count);
		tiles.resize(count.max(tiles.len()), gs.dummy_tile);
		for slot in tiles.iter_mut().take(count) {
			let made = gs.tiles.insert(Tile::default());
			Tile::construct_base(gs, made);
			*slot = made;
		}
		1
	}

	/// The resources' counts made anew, one per GOOD record, all 0; the tiles
	/// made for the map's size and its wraps set to 5 (both ways, and bit 2
	/// [what: not known]). True where the tiles' allocation failed.
	pub fn base_prepare_generation(cx: &mut Cx<'_>) -> u8 {
		let goods = Map::scenario_record(cx.gs, good_tag, -1, None);
		let map = &mut cx.gs.scenario.map;
		map.resource_counts = None;
		if goods != 0 {
			map.resource_counts = Some(vec![0; goods as usize]);
		}
		let made = Map::allocate_tiles_for_size(cx) as u8;
		cx.gs.scenario.map.wrap_flags = 5;
		if made == 0 { 1 } else { 0 }
	}

	pub fn city_site_value(gs: &mut GameState, x: i32, y: i32) -> i32 {
		Game::city_site_value(gs, x, y, no_player, true, None)
	}

	/// The count of the map's landmasses, compared signed by the original's
	/// callers: the stored count, or while the list is being built, its last
	/// less its free slots, plus one.
	pub fn continent_count(&self) -> i32 {
		let n = self.stored_continent_count;
		if n != 0 {
			return i32::from(n);
		}
		let free = self.landmasses.free_count as u32;
		let last = self.landmasses.last as u32;
		(last - free + 1) as i32
	}

	/// A tile constructed in each of the map's places, the tile's constructor
	/// inlined. 1 for all made, else 0.
	pub fn make_tiles(gs: &mut GameState, tiles: &mut Vec<TileRef>) -> u8 {
		let count = usize::from(gs.scenario.map.tile_count);
		tiles.resize(count.max(tiles.len()), gs.dummy_tile);
		for slot in tiles.iter_mut().take(count) {
			let made = gs.tiles.insert(Tile::default());
			Tile::construct(gs, made);
			*slot = made;
		}
		1
	}

	pub fn prepare_generation(cx: &mut Cx<'_>) -> u8 {
		let ok = Map::base_prepare_generation(cx);
		TradeNet::set_up(cx.gs);
		ok
	}

	/// A step of the progress dialog.
	pub fn progress(cx: &mut Cx<'_>) {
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
	pub fn scenario_record(
		gs: &GameState,
		tag: u32,
		index: i32,
		out: Option<&mut Option<i32>>,
	) -> u32 {
		gs.scenario.record(tag, index, out) as u32
	}

	pub fn set_resource_count(&mut self, resource: i32, count: i32) {
		match &mut self.resource_counts {
			Some(counts) => counts[resource as usize] = count,
			None => civ3_core::log::fatal(format_args!(
				"the map's resource counts written before they are made"
			)),
		}
	}

	pub fn tile_xy_forward(&self, x: i32, y: i32) -> TileRef {
		self.tile_xy(x, y)
	}

	/// The map is shown zoomed out [guess], which halves a tile's size on the
	/// screen.
	pub fn zoomed(&self, gs: &GameState) -> bool {
		gs.scenario.map_zoomed != 0
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn tile_counts_of_dimensions() {
		let map = |width, height| Map {
			width,
			height,
			..Map::default()
		};
		assert_eq!(map(100, 100).tile_count_for_dimensions(), 5000);
		assert_eq!(map(101, 100).tile_count_for_dimensions(), 0);
		assert_eq!(map(0, 100).tile_count_for_dimensions(), 0);
		assert_eq!(map(1000, 1000).tile_count_for_dimensions(), 0);
	}

	#[test]
	fn landmass_count_while_the_list_is_built() {
		let mut map = Map::default();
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
