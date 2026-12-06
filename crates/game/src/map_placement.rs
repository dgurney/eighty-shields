//! The map's placement rules (sites for cities, camps, huts, resources and
//! start locations; `map::map_placement`).

/// The map's slots the placements call (map::PlacementSlot).
pub mod placement_slot {
	/// 0x005d3830
	pub const evaluate_site_slot: u32 = 0x008;
	/// 0x005d16e0
	pub const progress_slot: u32 = 0x00c;
	pub const camp_site_ok_slot: u32 = 0x040;
	pub const resource_site_ok_slot: u32 = 0x044;
	pub const hut_site_ok_slot: u32 = 0x048;
	pub const city_site_blocked_slot: u32 = 0x064;
}

/// What keeps a city off a tile (map::SiteBlocked).
pub mod site_blocked {
	pub const site_open: i32 = 0;
	/// A city, another's building, or a barbarian camp.
	pub const site_taken: i32 = 2;
	/// Water terrain that allows no cities.
	pub const site_water: i32 = 3;
	/// Land terrain that allows no cities.
	pub const site_terrain: i32 = 4;
	/// Next to a city.
	pub const site_next_to_city: i32 = 5;
}
