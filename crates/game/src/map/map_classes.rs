//! The map's and its tiles' classes: the methods called through their
//! vtables that the base map's table (map_base_vtable, 0x006707d0) and the
//! tile base's (tile_base_vtable, 0x00670690) hold, each the function its
//! slot holds. The classes' identities are their `vtable` fields.

use civ3_base::diagnostics::vtable_purecall_trap;
use civ3_engine::game::folded_methods::method_noop_2;
use civ3_engine::timer::Word;

use crate::map::{Continent, ContinentRef};
use crate::map::{Map, Tile};
use crate::state::{Cx, GameState};

impl Map {
	/// A copy of the landmass added to the list.
	pub fn base_add_continent(_gs: &mut GameState, _from: &Continent) -> ContinentRef {
		vtable_purecall_trap("map_base_vtable", 0x18, "_purecall")
	}

	/// The map table at 0x00670120 reaches map_city_site_value (0x005d3830) at
	/// this slot.
	pub fn base_city_site_value(_gs: &mut GameState, _x: i32, _y: i32) -> i32 {
		vtable_purecall_trap("map_base_vtable", 0x8, "_purecall")
	}

	pub fn base_clear_continents(_gs: &mut GameState) {
		vtable_purecall_trap("map_base_vtable", 0x1c, "_purecall")
	}

	pub fn base_continent(&self, _index: i32) -> ContinentRef {
		vtable_purecall_trap("map_base_vtable", 0x84, "_purecall")
	}

	pub fn base_continent_count(&self) -> i32 {
		vtable_purecall_trap("map_base_vtable", 0x88, "_purecall")
	}

	/// The map table at 0x00670120 reaches map_progress_step (0x005d16e0) at
	/// this slot; the base's is the BIQ records' destructor callback, which
	/// does nothing.
	pub fn base_progress(_cx: &mut Cx<'_>) {
		civ3_engine::audio_helpers::biq_record_destruct();
	}

	pub fn base_reorder_continents(_gs: &mut GameState, _order: &[i32]) {
		vtable_purecall_trap("map_base_vtable", 0x20, "_purecall")
	}

	/// The record of a tag's index, its index in its section to `out`, or for
	/// -1 the section's count.
	pub fn base_scenario_record(
		_gs: &GameState,
		_tag: u32,
		_index: i32,
		_out: Option<&mut Option<i32>>,
	) -> u32 {
		vtable_purecall_trap("map_base_vtable", 0x8c, "_purecall")
	}

	pub fn base_tile_changed(&mut self, x: i32, y: i32) {
		method_noop_2(Word::Integer(x as u32), Word::Integer(y as u32));
	}

	/// The slot is the one many classes share that answers no
	/// (slot_answers_no).
	pub fn base_zoomed(&self, _gs: &GameState) -> bool {
		false
	}
}

impl Tile {
	/// The slot is a function the animation info's palette shares
	/// (method_dword_at_8).
	pub fn get_resource(&self) -> i32 {
		self.resource
	}

	/// The slot is DataIO's size getter, folded with it
	/// (DataIO::block_size).
	pub fn get_unit(&self) -> i32 {
		self.unit
	}
}
