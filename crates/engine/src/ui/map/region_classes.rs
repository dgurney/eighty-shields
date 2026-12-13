//! The regions' and region maps' classes: each class's identity, its
//! original vtable, and the methods called through it, each the function
//! its vtable's slot holds.

use civ3_base::Vtable;

use crate::regions::{HotSpot, Spot};

impl HotSpot {
	/// hot_spot_vtable, 0x006716f0
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(HOT_SPOT_VTABLE);

	/// The entries destroyed, the last first (hot_spot_vtable's slot 0
	/// of the first, its vector deleting destructor).
	pub fn delete_all(entries: &mut [HotSpot], entries_moving: u32) {
		for entry in entries.iter_mut().rev() {
			entry.destruct(entries_moving);
		}
	}
}

impl Spot {
	/// spot_vtable, 0x006716f4
	pub const CLASS_VTABLE: Vtable = civ3_base::vtable!(SPOT_VTABLE);
}
