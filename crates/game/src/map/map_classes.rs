//! The map's and its tiles' classes: the methods called through their
//! vtables that the base map's table (map_base_vtable, 0x006707d0) and the
//! tile base's (tile_base_vtable, 0x00670690) hold, each the function its
//! slot holds. The classes' identities are their `vtable` fields.

use civ3_base::diagnostics::vtable_purecall_trap;

use crate::map::{Map, Tile};
use crate::state::GameState;

impl Map {
	/// The base's slot of the landmasses' clear, which the base never fills
	/// in: a pure virtual call.
	pub fn base_clear_continents(_gs: &mut GameState) {
		vtable_purecall_trap("map_base_vtable", 0x1c, "_purecall")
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
