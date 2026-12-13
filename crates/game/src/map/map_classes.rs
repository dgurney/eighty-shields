//! The map's and its tiles' classes: the methods called through their
//! vtables that the base map's table (world_map_vtable, 0x006707d0) and the
//! tile base's (tile_base_vtable, 0x00670690) hold, each the function its
//! slot holds. The classes' identities are their `vtable` fields.

use civ3_base::diagnostics::vtable_purecall_trap;

use crate::map::{Civ3World, Tile};

impl Civ3World {
	/// The base's slot of the landmasses' clear, which the base never fills
	/// in: a pure virtual call.
	pub fn base_init_continents() {
		vtable_purecall_trap("world_map_vtable", 0x1c, "_purecall")
	}

	/// The record of a tag's index, its index in its section to `out`, or for
	/// -1 the section's count.
	pub fn base_query_scenario_data() -> u32 {
		vtable_purecall_trap("world_map_vtable", 0x8c, "_purecall")
	}
}

impl Tile {
	/// The slot is a function the animation info's palette shares
	/// (art_palette).
	pub fn resource(&self) -> i32 {
		self.resource
	}

	/// The slot is DataIO's size getter, folded with it
	/// (DataIO::block_size).
	pub fn stack_index(&self) -> i32 {
		self.stack_index
	}
}
