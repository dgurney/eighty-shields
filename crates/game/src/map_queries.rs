//! The map's queries (`map::map_queries`).

/// The most tiles a water body has to count as a fresh-water lake.
pub const LAKE_TILES: i32 = 20;

/// What keeps a colony off a tile (map::ColonyBlock).
pub mod colony_block {
	pub const COLONY_OK: i32 = 0;
	pub const COLONY_NO_RESOURCE: i32 = 1;
	pub const COLONY_TAKEN: i32 = 2;
	pub const COLONY_WATER: i32 = 3;
	pub const COLONY_TERRAIN: i32 = 4;
	pub const COLONY_TERRITORY: i32 = 6;
}
