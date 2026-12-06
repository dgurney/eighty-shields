//! The regions' and region maps' classes: each class's identity, its
//! original vtable, and the methods called through it, each the function
//! its vtable's slot holds.

use civ3_base::Vtable;

use crate::regions::{RegionEntry, RegionMap};
use crate::ui::map::regions::region_entry_delete;

impl RegionEntry {
	/// region_entry_vtable, 0x006716f0
	pub const class_vtable: Vtable = civ3_base::vtable!(region_entry_vtable);

	/// region_entry_vtable's slot 0 of the first of `entries`, the array it
	/// is the first of: `region_entry_delete`.
	pub fn delete_with(entries: &mut [RegionEntry], flags: u32, entries_moving: u32) {
		region_entry_delete(entries, flags as u8, entries_moving);
	}
}

impl RegionMap {
	/// region_map_vtable, 0x006716f4
	pub const class_vtable: Vtable = civ3_base::vtable!(region_map_vtable);
}
