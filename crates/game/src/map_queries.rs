//! The map's queries (`map::map_queries`).

/// The most tiles a water body has to count as a fresh-water lake.
pub const lake_tiles: i32 = 20;

/// What keeps a colony off a tile (map::ColonyBlock).
pub mod colony_block {
	pub const colony_ok: i32 = 0;
	pub const colony_no_resource: i32 = 1;
	pub const colony_taken: i32 = 2;
	pub const colony_water: i32 = 3;
	pub const colony_terrain: i32 = 4;
	pub const colony_territory: i32 = 6;
}
