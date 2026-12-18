//! The map's WRLD record of a save, its DataIO's (the map's
//! WorldRecord's) slots that write and read it, part by part, through the
//! DataIO's block.

use civ3_base::layout::SavedRange;
use civ3_base::raw::store;
use civ3_base::saved;

use crate::engine::dataio::{BlockBound, DataIO};
use crate::map::tile::tile_record_size;
use crate::map::{Civ3World, Tile, TileRef};
use crate::object_lifetimes::{
	global_place, read_record_at, save_load, save_tail, set_block_at, write_record_at,
};
use crate::state::{Cx, GameState};

// The map's parts as the record has them: the landmasses' count, the WMAP
// fields from largest_sea to wrap_flags, and the map's own, its WCHR
// record's fields.
const COUNT_PART: SavedRange = saved!(
	Civ3World,
	"stored_continent_count",
	"stored_continent_count"
);
const WMAP_PART: SavedRange = saved!(Civ3World, "largest_sea", "wrap_flags");
const OWN_PART: SavedRange = saved!(Civ3World, "world.aridity", "world.world_size");

/// The map's place, the global map of the scenario's.
fn map_place() -> BlockBound {
	global_place(civ3_base::symbols::globals::MAP)
}

/// The tile by its index, or the dummy tile beyond the map's tiles.
fn tile_of(gs: &GameState, index: u16) -> TileRef {
	gs.scenario.map.tile(gs, i32::from(index))
}

fn good_count(gs: &GameState) -> u32 {
	gs.scenario.resource_count as u32
}

fn write_part(gs: &mut GameState, part: &SavedRange, bytes: &mut [u8]) -> u32 {
	let map = &mut gs.scenario.map;
	let mut io = map.world_record;
	let n = write_record_at(&mut io, map_place(), &*map, part, bytes);
	map.world_record = io;
	n
}

fn read_part(gs: &mut GameState, part: &SavedRange, bytes: &[u8]) -> u32 {
	let map = &mut gs.scenario.map;
	let mut io = map.world_record;
	let n = read_record_at(&mut io, map_place(), &mut *map, part, bytes);
	map.world_record = io;
	n
}

impl Civ3World {
	/// The WRLD record's write: the map's parts, then its tiles', its
	/// landmasses' and its resources' counts.
	pub fn write_data(cx: &mut Cx<'_>, bytes: &mut [u8]) -> u32 {
		let mut n = write_part(cx.gs, &COUNT_PART, bytes);
		if n == 0 {
			return 0;
		}
		for part in [&WMAP_PART, &OWN_PART] {
			let k = write_part(cx.gs, part, &mut bytes[n as usize..]);
			if k == 0 {
				return 0;
			}
			n += k;
		}
		for i in 0..cx.gs.scenario.map.tile_count {
			let mut tile = tile_of(cx.gs, i);
			let k = tile.write(cx, &mut bytes[n as usize..]);
			if k == 0 {
				return 0;
			}
			n += k;
		}
		for k in 0..cx.gs.scenario.map.continent_count() {
			let mut landmass = cx.gs.scenario.map.continent(k);
			let r = landmass.write(cx, &mut bytes[n as usize..]);
			if r == 0 {
				return 0;
			}
			n += r;
		}
		if let Some(resource_counts) = cx.gs.scenario.map.resource_counts.as_ref() {
			let size = good_count(cx.gs).wrapping_mul(4);
			for b in (0..size).step_by(4) {
				store(bytes, (n + b) as usize, resource_counts[(b / 4) as usize]);
			}
			n += size;
		}
		n
	}

	/// The WRLD record's read: the map's parts (the old ones kept where the
	/// dimensions describe no map), the map made ready for them, then its
	/// tiles', its landmasses' and its resources' counts.
	pub fn read_data(cx: &mut Cx<'_>, bytes: &[u8]) -> u32 {
		let map = &cx.gs.scenario.map;
		let (previous_width, previous_height) = (map.width, map.height);
		let previous_wraps = map.wrap_flags;
		let previous_continents = map.stored_continent_count;
		let mut n = read_part(cx.gs, &COUNT_PART, bytes);
		if n == 0 {
			return 0;
		}
		let k = read_part(cx.gs, &WMAP_PART, save_tail(bytes, n));
		if k == 0 {
			return 0;
		}
		// WRLD derives its tile count from the dimensions before allocating
		// the map and path arrays.
		if cx.gs.scenario.map.tile_count_for_dimensions() == 0 {
			let map = &mut cx.gs.scenario.map;
			map.width = previous_width;
			map.height = previous_height;
			map.wrap_flags = previous_wraps;
			map.stored_continent_count = previous_continents;
			return 0;
		}
		n += k;
		if cx.gs.save_major >= 13 {
			let r = read_part(cx.gs, &OWN_PART, save_tail(bytes, n));
			if r == 0 {
				return 0;
			}
			n += r;
		}
		let wraps = cx.gs.scenario.map.wrap_flags;
		if !Civ3World::init_world(cx) {
			return 0;
		}
		cx.gs.scenario.map.wrap_flags = wraps;
		cx.gs.tile_record_version = -1;
		for i in 0..cx.gs.scenario.map.tile_count {
			let mut tile = tile_of(cx.gs, i);
			let r = tile.read(cx, save_tail(bytes, n));
			if r == 0 {
				return 0;
			}
			n += r;
		}
		let count = cx.gs.scenario.map.continent_count();
		Civ3World::set_num_continents(cx.gs, count);
		for k in 0..cx.gs.scenario.map.continent_count() {
			let mut landmass = cx.gs.scenario.map.continent(k);
			let r = landmass.read(cx, save_tail(bytes, n));
			if r == 0 {
				return 0;
			}
			n += r;
		}
		let size = good_count(cx.gs).wrapping_mul(4);
		if let Some(resource_counts) = cx.gs.scenario.map.resource_counts.as_mut() {
			for b in (0..size).step_by(4) {
				resource_counts[(b / 4) as usize] = save_load(bytes, n.wrapping_add(b));
			}
			n += size;
			Civ3World::alloc_resource_counts(cx.gs);
		}
		n
	}

	/// The WRLD record's size with its tiles'. Each tile's records are sized
	/// on a tile the original makes in its frame, into which it copies each
	/// tile in turn; the tile's destructor at the end (inlined) releases the
	/// effect it copied, the last tile's, which that tile still holds. Its
	/// size does not depend on what the tile holds (its blocks' extents are
	/// fixed), and nothing reads the rest of the copy. The frame's tile is
	/// one of the tiles' arena while the function runs.
	pub fn total_data_size(cx: &mut Cx<'_>) -> u32 {
		let mut n = 0u32;
		for part in [&COUNT_PART, &WMAP_PART, &OWN_PART] {
			let map = &mut cx.gs.scenario.map;
			set_block_at(&mut map.world_record, map_place(), part);
			n = n.wrapping_add(map.world_record.block_record_size());
		}
		let copy = cx.gs.tiles.insert(Tile::default());
		Tile::construct(cx.gs, copy);
		let count = cx.gs.scenario.map.tile_count;
		if count != 0 {
			let last = tile_of(cx.gs, count - 1);
			cx.gs.tiles[copy].effect = cx.gs.tiles[last].effect;
			n = n.wrapping_add(u32::from(count).wrapping_mul(tile_record_size(cx.gs, copy)));
		}
		for k in 0..cx.gs.scenario.map.continent_count() {
			let mut landmass = cx.gs.scenario.map.continent(k);
			n = n.wrapping_add(landmass.record_size(cx));
		}
		if cx.gs.scenario.map.resource_counts.is_some() {
			n = n.wrapping_add(good_count(cx.gs).wrapping_mul(4));
		}
		Tile::destroy(cx, copy);
		cx.gs.tiles.remove(copy);
		n
	}
}
