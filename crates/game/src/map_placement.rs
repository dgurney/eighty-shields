//! The map's placement rules (sites for cities, camps, huts, resources and
//! start locations; `map::map_placement`).

/// The map's slots the placements call (map::PlacementSlot).
pub mod placement_slot {
	/// 0x005d3830
	pub const EVALUATE_SITE_SLOT: u32 = 0x008;
	/// 0x005d16e0
	pub const PROGRESS_SLOT: u32 = 0x00c;
	pub const CAMP_SITE_OK_SLOT: u32 = 0x040;
	pub const RESOURCE_SITE_OK_SLOT: u32 = 0x044;
	pub const HUT_SITE_OK_SLOT: u32 = 0x048;
	pub const CITY_SITE_BLOCKED_SLOT: u32 = 0x064;
}

/// What keeps a city off a tile (map::SiteBlocked).
pub mod site_blocked {
	pub const SITE_OPEN: i32 = 0;
	/// A city, another's building, or a barbarian camp.
	pub const SITE_TAKEN: i32 = 2;
	/// Water terrain that allows no cities.
	pub const SITE_WATER: i32 = 3;
	/// Land terrain that allows no cities.
	pub const SITE_TERRAIN: i32 = 4;
	/// Next to a city.
	pub const SITE_NEXT_TO_CITY: i32 = 5;
}
