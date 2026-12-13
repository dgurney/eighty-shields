//! The map and its tiles. The map is part of the scenario
//! (`Scenario::map`); its tiles are objects of the game state's arena of
//! tiles, which the map's table names by handle, as the original's table of
//! pointers does. The map's methods are in `map/`'s modules, the tiles' in
//! `map::tile` and `map::tile_methods`.

pub mod continents;
pub mod map;
pub mod map_buildings;
pub mod map_classes;
pub mod map_generate;
pub mod map_generation;
pub mod map_life;
pub mod map_placement;
pub mod map_queries;
pub mod map_rivers;
pub mod map_save;
pub mod map_scenario;
pub mod map_slots;
pub mod map_terrain;
pub mod map_yields;
pub mod occupancy;
pub mod path_manager;
pub mod path_search;
pub mod paths;
pub mod sight;
pub mod target_finder;
pub mod territory;
pub mod tile;
pub mod tile_methods;

use civ3_base::hash::Hasher;
use civ3_base::layout::SavedRange;
use civ3_base::x86::divide_error;
use civ3_base::{Arena, Fields, Handle, Vtable, pointer_layout, saved};

use crate::engine::dataio::DataIOBase;
use crate::engine::map_renderer::Civ3Painter;
use crate::state::GameState;
use crate::tile_effect::TileEffectRef;
use crate::trash_array::LandmassList;

/// The scenario's map, the one map of the game, where the original keeps a
/// pointer to it (the renderer's, the tiles' methods' `tile_map`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TheMap;
pointer_layout!(TheMap);

/// `Tile` and its subclass `Civ3Tile` share this layout. Their vtables
/// distinguish the two during construction and select the `base_` methods.
/// The base holds the terrain and occupants. `Civ3Tile` adds the players'
/// views, saved alongside the base in four records by `io` at 0x3c.
#[derive(Fields, Clone, Default)]
pub struct Tile {
	/// Tile's, or TileBase's while the base's constructor runs
	pub vtable: Vtable,
	/// 0x04, a bit for each river edge, zero for none
	#[save(at = 0x4)]
	pub rivers: u8,
	/// 0x05, the player whose territory it is, 0 for none
	#[save(at = 0x5)]
	pub territory: u8,
	/// 0x06, nothing of the tile's writes it; saved
	#[hash(skip)]
	#[save(at = 0x6)]
	pub territory_padding: i16,
	/// 0x08, a GOOD record's index, or -1
	#[save(at = 0x8)]
	pub resource: i32,
	/// 0x0c, the slot of the first unit in the tile's stack, or -1
	#[save(at = 0xc)]
	pub stack_index: i32,
	/// 0x10, `Tile::getArtVert` packs the terrain sheet above the low sprite byte.
	#[save(at = 0x10)]
	pub art_vert: i32,
	/// 0x14, the flags of a record before version 4, which upgrade splits
	#[save(at = 0x14)]
	pub old_flags: u32,
	/// 0x18, the barbarian camp ID, used to index the tribes in play.
	#[save(at = 0x18)]
	pub barbarian_camp_id: i16,
	/// 0x1a, the id of the city on it, or -1
	#[save(at = 0x1a)]
	pub city_index: i16,
	/// 0x1c, the id of the colony, airbase, radar tower or outpost on it, or -1
	#[save(at = 0x1c)]
	pub satellite_index: i16,
	/// 0x1e, its CONT record's index
	#[save(at = 0x1e)]
	pub continent: i16,
	/// 0x20, the record's: Tile::current_version as written
	#[save(at = 0x20)]
	pub version: i8,
	/// 0x21, nothing of the tile's writes it; saved
	#[hash(skip)]
	#[save(at = 0x21)]
	pub version_padding: u8,
	/// 0x22, the id of the victory location on it (map_buildings' placement),
	/// -1 from reset
	#[save(at = 0x22)]
	pub victory_location: i16,
	/// 0x24, a razed city's ruins disappear when the tile is built on
	#[save(at = 0x24)]
	pub ruins: i32,
	/// 0x28, by Tile::Flags: Tile::overlays, terrain and features
	#[save(at = 0x28)]
	pub flags: [u32; 3],
	/// 0x34, added in tile version 5. Zero means dormant.
	#[save(at = 0x34)]
	pub volcano_state: i32,
	/// 0x38, an index of volcano_shake, the sideways shake of an erupting
	/// volcano (volcano_offset); 0 from reset; not saved
	pub shake: i32,
	/// 0x3c, its TILE record (TileIO)
	pub io: DataIOBase,
	/// 0x58, a bit per player: has explored it (players::reveal_tile)
	#[save(at = 0x58)]
	pub explored: u32,
	/// 0x5c, a bit per player in each: sees it now through its units, its
	/// colonies, airfields, radar towers and outposts, its territory
	#[save(at = 0x5c)]
	pub visible: [u32; 3],
	/// 0x68, a bit per tile of the 25 around it (neighbor_offset's 0 to 24)
	/// that a unit on it sees (map_refresh_tile)
	#[save(at = 0x68)]
	pub sight_mask: u32,
	/// 0x6c, the id of the city whose area it is in, or -1
	#[save(at = 0x6c)]
	pub city_area: i16,
	/// 0x6e, city ID for each player's trade network, or -1 if disconnected.
	#[save(at = 0x6e)]
	pub connected_city: [i16; 32],
	/// 0xae, per player, the low byte of the overlays they last saw
	#[save(at = 0xae)]
	pub seen_overlays: [u8; 32],
	/// 0xd0, a bit per player: sees it now through air reconnaissance
	#[save(at = 0xd0)]
	pub visible_by_recon: u32,
	/// 0xd4, a bit per player: one of its radar towers covers it
	#[save(at = 0xd4)]
	pub radar_cover: u32,
	/// 0xd8, an animated effect on it, which reset releases, or none; not
	/// saved. The sizing copy in WorldRecord::record_size releases the last
	/// tile's effect while the map can still hold it, so the walk counts
	/// only whether it is there.
	#[hash(presence)]
	pub effect: Option<TileEffectRef>,
}

pub type TileRef = Handle<Tile>;

impl Tile {
	/// The record version the game writes, which reading a record and reset
	/// set. Reads skip the second record before version 3 and the third
	/// before 5, and a record of version 6 from a saved game before minor 8
	/// has 12 bytes more before the fourth.
	pub const CURRENT_VERSION: i8 = 6;

	// The flags, by their index in `flags` (the methods' `kind`).
	/// What is built or found on it: the Overlay bits; seen_overlays has
	/// the low byte.
	pub const OVERLAYS: usize = 0;
	/// The terrain: the type in bits 12 to 15, the base in 8 to 11.
	pub const TERRAIN: usize = 1;
	/// Includes the scenario flags, bonus shields, rivers, and landmarks.
	pub const FEATURES: usize = 2;

	// Bits of the features word.
	pub const INITIALLY_REVEALED: u32 = 1 << 15;
	pub const BONUS_SHIELD: u32 = 1 << 16;
	pub const START_LOCATION: u32 = 1 << 19;

	// Bits of the overlays, as their methods name them (Tile::Overlay).
	pub const ROAD: u32 = 1 << 0;
	pub const RAILROAD: u32 = 1 << 1;
	pub const MINE: u32 = 1 << 2;
	pub const IRRIGATION: u32 = 1 << 3;
	pub const FORTRESS: u32 = 1 << 4;
	pub const GOODY_HUT: u32 = 1 << 5;
	pub const POLLUTION: u32 = 1 << 6;
	/// A barbarian camp.
	pub const CAMP: u32 = 1 << 7;
	pub const CRATERS: u32 = 1 << 8;
	pub const BARRICADE: u32 = 1 << 28;
	pub const AIRFIELD: u32 = 1 << 29;
	pub const RADAR: u32 = 1 << 30;
	pub const OUTPOST: u32 = 1 << 31;

	// The terrain types, as the TERR records are ordered; set_terrain takes
	// `any` for the tile's base (Tile::Terrain).
	pub const DESERT: i32 = 0;
	pub const PLAINS: i32 = 1;
	pub const GRASSLAND: i32 = 2;
	pub const TUNDRA: i32 = 3;
	pub const FLOOD_PLAIN: i32 = 4;
	pub const HILLS: i32 = 5;
	pub const MOUNTAINS: i32 = 6;
	pub const FOREST: i32 = 7;
	pub const JUNGLE: i32 = 8;
	pub const MARSH: i32 = 9;
	pub const VOLCANO: i32 = 10;
	pub const COAST: i32 = 11;
	pub const SEA: i32 = 12;
	pub const OCEAN: i32 = 13;
	pub const ANY: i32 = 14;

	// The vtable's slots (thiscall), as their methods do. `player` is the
	// player who looks (0 for what is there), whose seen_overlays the
	// tile's overlays() answers with where it is out of that player's sight.
	/// () -> flags[terrain]
	pub const TERRAIN_BITS_SLOT: u32 = 0x000;
	/// (type): the base, a land type below flood_plain, else grassland
	pub const SET_LAND_BASE_SLOT: u32 = 0x004;
	/// (type): the base, a water type, else coast below it, ocean above
	pub const SET_WATER_BASE_SLOT: u32 = 0x008;
	/// (type), or `any` for the base
	pub const SET_TERRAIN_SLOT: u32 = 0x00c;
	/// (flags)
	pub const SCALAR_DELETING_DESTRUCTOR_SLOT: u32 = 0x010;
	/// (old_format): after reading a record of an older version
	pub const CONVERT_OLD_BIT_DATA_SLOT: u32 = 0x014;
	/// (player) -> bool
	pub const HAS_AIRFIELD_SLOT: u32 = 0x018;
	/// (player) -> bool
	pub const HAS_BARBARIAN_CAMP_SLOT: u32 = 0x01c;
	/// () -> bool, bit 23 of the features: Civ3World::find_choke_points
	pub const IS_CHOKEPOINT_SLOT: u32 = 0x020;
	/// () -> `version` where it is 2 to 4, else 0
	pub const VERSION_SLOT: u32 = 0x024;
	/// () -> bool, `version` is 2 to 4
	pub const HAS_VALID_VERSION_SLOT: u32 = 0x028;
	/// (v): `version` = v where it is 2 to 4, else 0
	pub const SET_VERSION_SLOT: u32 = 0x02c;
	/// () -> 0 or 1, forest with bit 21 of the features
	pub const IS_EVERGREEN_FOREST_SLOT: u32 = 0x030;
	/// (player) -> bool
	pub const HAS_FORTRESS_SLOT: u32 = 0x034;
	/// (player) -> bool
	pub const HAS_BARRICADE_SLOT: u32 = 0x038;
	/// (player) -> bool
	pub const HAS_GOODY_HUT_SLOT: u32 = 0x03c;
	/// () -> 0 or 1
	pub const IS_HILLS_OR_MOUNTAINS_SLOT: u32 = 0x040;
	/// (player) -> bool
	pub const HAS_IRRIGATION_SLOT: u32 = 0x044;
	/// (player) -> bool
	pub const HAS_MINE_SLOT: u32 = 0x048;
	/// (player) -> bool
	pub const HAS_OUTPOST_SLOT: u32 = 0x04c;
	/// (player) -> bool
	pub const HAS_POLLUTION_SLOT: u32 = 0x050;
	/// (player) -> bool
	pub const HAS_CRATERS_SLOT: u32 = 0x054;
	/// (player) -> 0 or 1
	pub const CAN_BE_CLEANED_UP_SLOT: u32 = 0x058;
	/// (player) -> bool; a tile's own: none on a city's or colony's whose owner lacks the tech
	pub const HAS_RAILROAD_SLOT: u32 = 0x05c;
	/// () -> 0 or 1
	pub const HAS_RIVER_SLOT: u32 = 0x060;
	/// (player) -> bool; as has_railroad
	pub const HAS_ROAD_SLOT: u32 = 0x064;
	/// () -> bool
	pub const HAS_SATELLITE_SLOT: u32 = 0x068;
	/// () -> bool
	pub const HAS_BONUS_SHIELD_SLOT: u32 = 0x06c;
	/// () -> bool
	pub const IS_INITIALLY_REVEALED_SLOT: u32 = 0x070;
	/// () -> 0 or 1, mountains with bit 20 of the features
	pub const IS_SNOWY_MOUNTAIN_SLOT: u32 = 0x074;
	/// () -> 0 or 1, bit 29 of the features
	pub const IS_LANDMARK_SLOT: u32 = 0x078;
	/// (bool)
	pub const SET_LANDMARK_SLOT: u32 = 0x07c;
	/// () -> bool
	pub const HAS_START_LOCATION_SLOT: u32 = 0x080;
	/// (player) -> bool
	pub const HAS_RADAR_SLOT: u32 = 0x084;
	/// () -> bool, victory_location is not -1
	pub const HAS_VICTORY_LOCATION_SLOT: u32 = 0x088;
	/// () -> 0 or 1, coast, sea or ocean
	pub const IS_WATER_SLOT: u32 = 0x08c;
	/// () -> ruins
	pub const GET_RUINS_SLOT: u32 = 0x090;
	/// () -> rivers, in al
	pub const GET_RIVERS_SLOT: u32 = 0x094;
	/// () -> territory, in al
	pub const GET_TERRITORY_SLOT: u32 = 0x098;
	/// () -> resource
	pub const GET_RESOURCE_SLOT: u32 = 0x09c;
	/// () -> stack_index
	pub const GET_STACK_INDEX_SLOT: u32 = 0x0a0;
	/// () -> art_vert
	pub const GET_ART_VERT_SLOT: u32 = 0x0a4;
	/// (player) -> the overlays as the player knows them (a byte if out of sight)
	pub const GET_OVERLAYS_SLOT: u32 = 0x0a8;
	/// () -> flags[features]
	pub const GET_FEATURES_SLOT: u32 = 0x0ac;
	/// () -> barbarian_camp_id, in ax
	pub const GET_BARBARIAN_CAMP_ID_SLOT: u32 = 0x0b0;
	/// () -> city_index, in ax
	pub const GET_CITY_INDEX_SLOT: u32 = 0x0b4;
	/// () -> continent, in ax
	pub const GET_CONTINENT_SLOT: u32 = 0x0b8;
	/// () -> satellite_index, in ax
	pub const GET_SATELLITE_INDEX_SLOT: u32 = 0x0bc;
	/// () -> victory_location, in ax
	pub const GET_VICTORY_LOCATION_SLOT: u32 = 0x0c0;
	/// () -> bits 8 to 11 of the terrain
	pub const BASE_TERRAIN_SLOT: u32 = 0x0c4;
	/// () -> bits 12 to 15 of the terrain
	pub const TERRAIN_TYPE_SLOT: u32 = 0x0c8;
	/// (kind, mask, x, y); a tile's own updates the map's display at (x, y)
	pub const CLEAR_FLAGS_SLOT: u32 = 0x0cc;
	/// (mask): reset_river once none is left
	pub const CLEAR_RIVERS_SLOT: u32 = 0x0d0;
	/// (): rivers and their features, and a flood plain becomes desert
	pub const RESET_RIVER_SLOT: u32 = 0x0d4;
	/// (v)
	pub const SET_ART_VERT_SLOT: u32 = 0x0d8;
	/// (v)
	pub const SET_BARBARIAN_CAMP_ID_SLOT: u32 = 0x0dc;
	/// (kind, mask, x, y); as clear_flags
	pub const SET_FLAGS_SLOT: u32 = 0x0e0;
	/// (id): ruins = 0 for one that is not -1
	pub const SET_CITY_INDEX_SLOT: u32 = 0x0e4;
	/// (v)
	pub const SET_CONTINENT_SLOT: u32 = 0x0e8;
	/// (v); a tile's own updates the city whose area it is in
	pub const SET_RESOURCE_SLOT: u32 = 0x0ec;
	/// (v)
	pub const SET_RUINS_SLOT: u32 = 0x0f0;
	/// (mask): a desert becomes a flood plain
	pub const ADD_RIVERS_SLOT: u32 = 0x0f4;
	/// (id): as set_city_index_index
	pub const SET_SATELLITE_INDEX_SLOT: u32 = 0x0f8;
	/// () -> volcano_state
	pub const GET_VOLCANO_STATE_SLOT: u32 = 0x0fc;
	/// (v)
	pub const SET_VOLCANO_STATE_SLOT: u32 = 0x100;
	/// (id)
	pub const SET_STACK_INDEX_SLOT: u32 = 0x104;
	/// (player)
	pub const SET_TERRITORY_SLOT: u32 = 0x108;
	/// (v)
	pub const SET_VICTORY_LOCATION_SLOT: u32 = 0x10c;
	/// (which, 0 to 0x11) -> bool, through the has_ methods for player 0
	pub const HAS_OVERLAY_SLOT: u32 = 0x110;
	/// () -> the owner of the city on it, or -1; the base's -1
	pub const CITY_OWNER_SLOT: u32 = 0x114;
	/// () -> the owner of the satellite on it, or -1; the base's -1
	pub const SATELLITE_OWNER_SLOT: u32 = 0x118;
	/// () -> the terrain produced by this tile's worker job, or -1
	pub const TERRAIN_AFTER_WORKER_JOB_SLOT: u32 = 0x11c;
	/// () -> the terrain produced by pollution, or -1
	pub const TERRAIN_AFTER_POLLUTION_SLOT: u32 = 0x120;
	/// (which, 1 to 0x11)
	pub const ADD_OVERLAY_SLOT: u32 = 0x124;
	/// (type, x, y): set_*_base and set_terrain, and the map told
	pub const CHANGE_TERRAIN_SLOT: u32 = 0x128;
	/// (type): the tile's fields, then the base's (tile_base_reset)
	pub const RESET_SLOT: u32 = 0x12c;
	/// (which, 0 to 0x11)
	pub const REMOVE_OVERLAY_SLOT: u32 = 0x130;
	pub const SLOT_COUNT: u32 = 0x134 / 4;

	/// Its landmass, as its slot gives it.
	pub fn landmass_of(&self) -> i16 {
		self.continent()
	}
}

/// A landmass, of land or water (a CONT record): what the queries of the
/// cities read of it, and its list item's vtable, which the CONT section's
/// reader puts back on its local record before the DataIO's destructor.
#[derive(Fields, Clone, Default)]
pub struct Continent {
	/// 0x00, the DataIO base, "CONT"
	pub io: DataIOBase,
	/// 0x1c, the list-item base
	pub item_vtable: Vtable,
	/// 0x20, 1 for land, 0 for water: its reset's argument is whether it is
	/// water
	#[save(at = 0x20)]
	pub is_land: i32,
	/// 0x24, water bodies with more than 20 tiles count as large seas
	#[save(at = 0x24)]
	pub tile_count: i32,
}

pub type ContinentRef = Handle<Continent>;

pub const CONTINENT_BLOCK: SavedRange = saved!(Continent, "is_land", "tile_count");

/// The WCHR record, the world's settings at the map's 0x04, each as chosen
/// on the World Setup screen and as the map was made
/// (Civ3World::pick_random_characteristics), and the world's size. The names are
/// conquests.ini's keys' (WorldAridity, ActualWorldAridity and so on). The
/// WCHR section's reader sets each setting to 1 and the world size to 2
/// before it reads the record.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct WorldCharacteristics {
	/// 0x00 (the map's 0x004), the climate: arid, normal, wet
	pub aridity: i32,
	/// 0x04
	pub final_aridity: i32,
	/// 0x08, none (-1), sedentary, roaming, restless, raging, random (4)
	pub chosen_barbarian_activity: i32,
	/// 0x0c, the final one
	pub barbarian_activity: i32,
	/// 0x10, archipelago, continents, pangaea (the screen's right to left)
	pub landmass: i32,
	/// 0x14
	pub final_landmass: i32,
	/// 0x18, 80%, 70%, 60% water; 4 gives 40%, which no screen offers
	pub ocean_coverage: i32,
	/// 0x1c
	pub final_ocean_coverage: i32,
	/// 0x20, cool, temperate, warm (the screen's right to left)
	pub temperature: i32,
	/// 0x24
	pub final_temperature: i32,
	/// 0x28, 3, 4, 5 billion years
	pub age: i32,
	/// 0x2c
	pub final_age: i32,
	/// 0x30, a WSIZ index
	pub world_size: i32,
}

impl WorldCharacteristics {
	/// A chosen setting of 0 to 2 is one of the screen's three choices (from
	/// the left but for the landmass and the temperature); this one is
	/// "random", which the generation draws, as it does the barbarians' own.
	pub const RANDOM_CHOICE: i32 = 3;
	pub const RANDOM_BARBARIANS: i32 = 4;
	// The landmass's values (WorldCharacteristics::Landmass).
	pub const ARCHIPELAGO: i32 = 0;
	pub const CONTINENTS: i32 = 1;
	pub const PANGAEA: i32 = 2;
}

/// The map's record of a worker job, by the job's index
/// (biq::TerraformImprovement's jobs): the overlay bits it adds and those it takes
/// off, the bits the tile must have for it, its TFRM record, and where not
/// -1, that it changes the terrain (the tile's TERR record's worker_job
/// names it).
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct TerrainImp {
	/// 0x00
	pub adds: u32,
	/// 0x04
	pub removes: u32,
	/// 0x08
	pub needs: u32,
	/// 0x0c, a TFRM index
	pub worker_job: i32,
	/// 0x10, `Tile::FOREST` to plant, `Tile::ANY` to expose the base terrain, or -1 for no change.
	pub terrain_change_to: i32,
}

/// A place on the map, as Civ3World::tile_coords gives a tile index back.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct TileCoords {
	pub x: i32,
	pub y: i32,
}

/// Single-step coordinate wrap matching the original map wrapping
/// arithmetic.
pub fn wrap_coord(v: i32, size: i32, wraps: bool) -> i32 {
	if !wraps {
		v
	} else if v < 0 {
		v + size
	} else if v >= size {
		v - size
	} else {
		v
	}
}

/// The map: its base (MapBase, 0x000 to 0x1f3, vtable 0x006707d0), its WRLD
/// record (`world_record`, map_io_vtable, whose methods take the map from
/// it) and the map's own fields, the scenario's from 0x3e64 to its end. A
/// row holds width / 2 tiles (tiles exist where x + y is even, most likely:
/// Civ3's diamond map). The WMAP record is the fields from 0x14c to 0x1f3.
/// The base's constructor (map::construct_base) writes the settings, the
/// worker jobs and the sizes, the map's (map::construct) its DataIO, its
/// list of landmasses and its renderer. The base and the map are one type,
/// told apart by `vtable`; the base's versions of the methods the map
/// overrides are `base_` methods.
#[derive(Fields, Clone, Default)]
pub struct Civ3World {
	/// The map's (0x00670120) but while its base is built or destroyed
	pub vtable: Vtable,
	/// 0x004, the WCHR record
	#[save(at = 0x4)]
	pub world: WorldCharacteristics,
	/// 0x038, the generation's regions, while Map_impl_generate has them
	/// allocated: per landmass, the count of its regions
	#[hash(presence)]
	pub landmass_regions: Option<Vec<u16>>,
	/// 0x03c, per tile, its region of its landmass, 0xffff for none
	#[hash(presence)]
	pub tile_regions: Option<Vec<u16>>,
	/// 0x040, unsigned in every compare
	pub tile_count: u16,
	/// 0x044, one per worker job
	pub jobs: [TerrainImp; 13],
	/// 0x148, tile_count of them, or none; the tiles' constructors cannot
	/// fail here, so the table names a tile at each place
	#[hash(custom)]
	pub tiles: Option<Vec<TileRef>>,
	/// 0x14c, one per GOOD record [community: C3X's name], or none
	#[hash(presence)]
	pub resource_counts: Option<Vec<i32>>,
	/// 0x150, WMAP's: the first sea of the landmasses in order, land first
	/// and the largest first (Civ3World::reorder_continents); the landmasses'
	/// clear sets -1, which CONT's reader undoes
	#[save(at = 0x150)]
	pub largest_sea: i32,
	/// 0x154
	#[save(at = 0x154)]
	pub height: i32,
	/// 0x158, as WSIZ's [community: C3X's name]
	#[save(at = 0x158)]
	pub civ_distance: i32,
	/// 0x15c, as WSIZ's [community: C3X's name]
	#[save(at = 0x15c)]
	pub civ_count: i32,
	/// 0x160, integer square root of the stored 16-bit tile count
	#[save(at = 0x160)]
	pub tile_count_sqrt: i32,
	/// 0x164, preserved in WMAP and WRLD. Map generation clears it.
	#[save(at = 0x164)]
	pub reserved_map_word: i32,
	/// 0x168
	#[save(at = 0x168)]
	pub width: i32,
	/// 0x16c, -1 from WMAP's reset [community: C3X's Starting_Locations]
	#[save(at = 0x16c)]
	pub start_locations: [i32; 32],
	/// 0x1ec [community: the map's random seed, C3X's Seed]
	#[save(at = 0x1ec)]
	pub seed: i32,
	/// 0x1f0, Civ3World::wraps_x and wraps_y
	#[save(at = 0x1f0)]
	pub wrap_flags: u32,
	/// 0x1f4, its WRLD record, with the tiles' after it; the save's after
	/// the players' (before them from minor 9)
	pub world_record: DataIOBase,
	/// 0x210, suppresses resource notices and marks preplaced cities in the replay
	pub placing_scenario: u8,
	/// 0x214, one per landmass, by a tile's `landmass`
	#[hash(presence)]
	pub continents: Option<Vec<ContinentRef>>,
	/// 0x218, the landmasses, by id (vtable 0x0066a668, whose one slot is
	/// the list's scalar deleting destructor). The original count at
	/// 0x005dc360 uses stored_continent_count when positive and last -
	/// free_count + 1 while the list is being built. Clearing the list sets
	/// free_count to 0 and last to -1.
	pub landmasses: LandmassList,
	/// 0x230, set before allocating the array at 0x005d8bd9
	#[save(at = 0x230)]
	pub stored_continent_count: u16,
	/// 0x234, its renderer, a member in place past the fields above, the
	/// global map_renderer of the scenario's map; made last and ended first
	/// of its members. The walk reads its surface's class.
	pub renderer: Civ3Painter,
}

/// Which class's query_scenario_data a lookup captured (MapBase's
/// capture_scenario_record).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ScenarioRecordLookup {
	Map,
	Base,
}

impl ScenarioRecordLookup {
	/// The record of a tag's index (its index in its section to `out`), or
	/// for -1 the section's count, by the captured class's slot.
	pub fn call(self, gs: &GameState, tag: u32, index: i32, out: Option<&mut Option<i32>>) -> u32 {
		match self {
			ScenarioRecordLookup::Map => Civ3World::query_scenario_data(gs, tag, index, out),
			ScenarioRecordLookup::Base => Civ3World::base_query_scenario_data(),
		}
	}

	/// The index in its section of a tag's record of `index`, by the captured
	/// class's slot; none past the section's count.
	pub fn index(self, gs: &GameState, tag: u32, index: i32) -> Option<i32> {
		let mut found = None;
		self.call(gs, tag, index, Some(&mut found));
		found
	}
}

impl Civ3World {
	// Bits of wrap_flags in WMAP and WRLD.
	pub const WRAPS_X: u32 = 1 << 0;
	pub const WRAPS_Y: u32 = 1 << 1;
	/// Drawn on the two outer rows at each pole unless the map wraps vertically.
	pub const POLAR_ICECAPS: u32 = 1 << 2;
	pub const DEFAULT_WRAP_FLAGS: u32 = Self::WRAPS_X | Self::POLAR_ICECAPS;

	// The vtable's slots (thiscall) that hand-written code calls.
	/// (count) -> bool in al: the map's tiles made for `count`
	/// (map_allocate_tiles).
	pub const ALLOCATE_TILES_SLOT: u32 = 0x000;
	/// () -> bool in al: the tiles made for the map's width and height
	/// (map_allocate_tiles_for_size).
	pub const ALLOCATE_TILES_FOR_SIZE_SLOT: u32 = 0x004;
	/// (): the tiles deleted (map_free_tiles).
	pub const FREE_TILES_SLOT: u32 = 0x010;
	/// (): the list of landmasses completed, as the CONT section's reader
	/// completes it (map_finish_continents), and sorted, the land's first
	/// and the largest first (map_finish_sorted_continents; the base
	/// map's, map_sort_continents).
	pub const FINISH_SORTED_CONTINENTS_SLOT: u32 = 0x014;
	/// (Continent*): a copy of the landmass added to the list.
	pub const ADD_CONTINENT_SLOT: u32 = 0x018;
	/// (): the list of landmasses emptied (map_clear_continents).
	pub const CLEAR_CONTINENTS_SLOT: u32 = 0x01c;
	/// (int* order): the landmasses' records put in that order of their
	/// numbers (map_reorder_continents).
	pub const REORDER_CONTINENTS_SLOT: u32 = 0x020;
	/// () -> bool, in al: the map is shown zoomed out [guess], which
	/// halves a tile's size on the screen.
	pub const ZOOMED_SLOT: u32 = 0x028;
	/// (x, y) -> the tile at (x, y) by tile_unchecked, of tile_at's index
	/// but unchecked.
	pub const TILE_XY_SLOT: u32 = 0x030;
	/// (index) -> tiles[index], unchecked.
	pub const TILE_UNCHECKED_SLOT: u32 = 0x034;
	/// () -> bool in al: the map made ready for a new generation
	/// (map_prepare_generation).
	pub const PREPARE_GENERATION_SLOT: u32 = 0x050;
	/// (x, y, count) -> bool in al: a lake among the first `count` tiles
	/// around (x, y) (map_lake_within).
	pub const LAKE_WITHIN_SLOT: u32 = 0x054;
	/// (tiles) -> bool in al: a tile made for each of the map's into the
	/// array (map_make_tiles, the base's map_base_make_tiles).
	pub const MAKE_TILES_SLOT: u32 = 0x04c;
	/// (x, y) -> bool in al: fresh water at or near (x, y)
	/// (map_has_fresh_water).
	pub const HAS_FRESH_WATER_SLOT: u32 = 0x060;
	/// (tile, player, colonies) -> what keeps a colony off the tile
	/// (map_colony_block).
	pub const COLONY_BLOCK_SLOT: u32 = 0x068;
	/// (x, y, x2, y2, limit) -> the number (neighbor_offset's) of the
	/// place (x2, y2) around (x, y), the shorter way round whether or not
	/// the map wraps (map_neighbor_index).
	pub const NEIGHBOR_INDEX_SLOT: u32 = 0x070;
	/// (): the landmasses found again (Civ3World::find_continents).
	pub const FIND_LANDMASSES_SLOT: u32 = 0x07c;
	/// (): the terrain's fixes after a reset (0x005ebe80).
	pub const FIX_TERRAIN_SLOT: u32 = 0x080;
	/// (index) -> &continents[index], unchecked (Civ3World::continent).
	pub const CONTINENT_SLOT: u32 = 0x084;
	/// () -> the count of the landmasses (continent_count).
	pub const CONTINENT_COUNT_SLOT: u32 = 0x088;
	/// (tag, index, void** out): the game's scenario's record accessor,
	/// whatever map it is called on; for an index of -1, the section's
	/// count, out left alone.
	pub const SCENARIO_RECORD_SLOT: u32 = 0x08c;
	/// The tile index of (x, y): a row holds width / 2 tiles, so the index
	/// is (width / 2) * y + x / 2; the original halves the width with an
	/// arithmetic shift and x's low word, and keeps the index's low word,
	/// whatever that makes of coordinates outside the map. (Only bit 31
	/// tells the arithmetic shift from a logical one, and no bit of the
	/// product above 15 reaches the index.)
	pub fn tile_index(&self, x: i32, y: i32) -> i32 {
		(((self.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff) as i32
	}

	/// Inverse of tile_index for a 16-bit tile index; `function` names the
	/// caller in the divide error of a map without width.
	pub fn tile_coords(&self, index: i32, function: &str) -> TileCoords {
		let half = self.width >> 1;
		if half == 0 {
			divide_error(function);
		}
		let i = index & 0xffff;
		let y = i / half;
		TileCoords {
			x: ((y & 1) as u32 + (i % half) as u32 * 2) as i32,
			y,
		}
	}

	/// x wrapped around a map that wraps east to west.
	pub fn wrap_x(&self, x: i32) -> i32 {
		wrap_coord(x, self.width, self.wrap_flags & Self::WRAPS_X != 0)
	}

	/// y wrapped around a map that wraps north to south.
	pub fn wrap_y(&self, y: i32) -> i32 {
		wrap_coord(y, self.height, self.wrap_flags & Self::WRAPS_Y != 0)
	}

	/// Whether (x, y) is on the map, unwrapped.
	pub fn in_bounds(&self, x: i32, y: i32) -> bool {
		(0..self.width).contains(&x) && (0..self.height).contains(&y)
	}

	/// The tile at an index of the map's tiles, or the dummy tile for an
	/// index outside them, or for a map without its tiles.
	pub fn tile(&self, gs: &GameState, index: i32) -> TileRef {
		let Some(tiles) = &self.tiles else {
			return gs.dummy_tile;
		};
		if index < 0 || index >= i32::from(self.tile_count) {
			return gs.dummy_tile;
		}
		tiles[index as usize]
	}

	/// The tile at (x, y), by tile_index's index.
	pub fn tile_at(&self, gs: &GameState, x: i32, y: i32) -> TileRef {
		self.tile(gs, self.tile_index(x, y))
	}

	/// The record lookup of the map's class now, called later (the original
	/// loads the slot before its other calls).
	pub fn capture_scenario_record(&self) -> ScenarioRecordLookup {
		if self.vtable == civ3_base::vtable!(CIV3_WORLD_VTABLE) {
			ScenarioRecordLookup::Map
		} else {
			ScenarioRecordLookup::Base
		}
	}

	/// The walk of the map: its fields, with only the
	/// presence of the arrays the generation, the resources and the
	/// landmasses allocate apart, and its renderer by its surface's class;
	/// then its tiles, by its table (delete_tiles deletes them and clears it).
	pub fn visit_in(&self, h: &mut Hasher<'_>, tiles: &Arena<Tile>) {
		h.fields(self);
		h.group("tiles", |h| {
			if self.tile_count == 0 {
				return h.note("empty table");
			}
			match &self.tiles {
				Some(table) if table.len() >= usize::from(self.tile_count) => {
					for (i, &tile) in table[..usize::from(self.tile_count)].iter().enumerate() {
						h.item(i as i64, tiles.get(tile));
					}
				}
				_ => h.note("unreadable tile table"),
			}
		});
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::engine::{check_layout, check_saves};

	#[test]
	fn layouts() {
		// The original layout of Tile.
		check_layout::<Tile>(
			0xdc,
			&[
				("vtable", 0x0),
				("rivers", 0x4),
				("territory", 0x5),
				("territory_padding", 0x6),
				("resource", 0x8),
				("stack_index", 0xc),
				("art_vert", 0x10),
				("old_flags", 0x14),
				("barbarian_camp_id", 0x18),
				("city_index", 0x1a),
				("satellite_index", 0x1c),
				("continent", 0x1e),
				("version", 0x20),
				("version_padding", 0x21),
				("victory_location", 0x22),
				("ruins", 0x24),
				("flags", 0x28),
				("volcano_state", 0x34),
				("shake", 0x38),
				("io", 0x3c),
				("explored", 0x58),
				("visible", 0x5c),
				("sight_mask", 0x68),
				("city_area", 0x6c),
				("connected_city", 0x6e),
				("seen_overlays", 0xae),
				("visible_by_recon", 0xd0),
				("radar_cover", 0xd4),
				("effect", 0xd8),
			],
		);
		check_saves::<Tile>(&[
			("rivers", 0x4, 0x1),
			("territory", 0x5, 0x1),
			("territory_padding", 0x6, 0x2),
			("resource", 0x8, 0x4),
			("stack_index", 0xc, 0x4),
			("art_vert", 0x10, 0x4),
			("old_flags", 0x14, 0x4),
			("barbarian_camp_id", 0x18, 0x2),
			("city_index", 0x1a, 0x2),
			("satellite_index", 0x1c, 0x2),
			("continent", 0x1e, 0x2),
			("version", 0x20, 0x1),
			("version_padding", 0x21, 0x1),
			("victory_location", 0x22, 0x2),
			("ruins", 0x24, 0x4),
			("flags", 0x28, 0xc),
			("volcano_state", 0x34, 0x4),
			("explored", 0x58, 0x4),
			("visible", 0x5c, 0xc),
			("sight_mask", 0x68, 0x4),
			("city_area", 0x6c, 0x2),
			("connected_city", 0x6e, 0x40),
			("seen_overlays", 0xae, 0x20),
			("visible_by_recon", 0xd0, 0x4),
			("radar_cover", 0xd4, 0x4),
		]);
		check_layout::<Continent>(
			0x28,
			&[
				("io", 0x0),
				("item_vtable", 0x1c),
				("is_land", 0x20),
				("tile_count", 0x24),
			],
		);
		check_saves::<Continent>(&[("is_land", 0x20, 0x4), ("tile_count", 0x24, 0x4)]);
		assert_eq!(
			(CONTINENT_BLOCK.file_first, CONTINENT_BLOCK.size()),
			(0x20, 8)
		);
		check_layout::<WorldCharacteristics>(
			0x34,
			&[("aridity", 0x0), ("final_age", 0x2c), ("world_size", 0x30)],
		);
		check_layout::<TerrainImp>(
			0x14,
			&[("adds", 0x0), ("needs", 0x8), ("terrain_change_to", 0x10)],
		);
		// Original layout of Map up to the renderer's first word; the map is
		// 0x21124 bytes.
		check_layout::<Civ3World>(
			0x21124,
			&[
				("vtable", 0x0),
				("world", 0x4),
				("landmass_regions", 0x38),
				("tile_regions", 0x3c),
				("tile_count", 0x40),
				("jobs", 0x44),
				("tiles", 0x148),
				("resource_counts", 0x14c),
				("largest_sea", 0x150),
				("height", 0x154),
				("civ_distance", 0x158),
				("civ_count", 0x15c),
				("tile_count_sqrt", 0x160),
				("reserved_map_word", 0x164),
				("width", 0x168),
				("start_locations", 0x16c),
				("seed", 0x1ec),
				("wrap_flags", 0x1f0),
				("world_record", 0x1f4),
				("placing_scenario", 0x210),
				("continents", 0x214),
				("landmasses", 0x218),
				("stored_continent_count", 0x230),
				("renderer", 0x234),
			],
		);
		check_saves::<Civ3World>(&[
			("world", 0x4, 0x34),
			("largest_sea", 0x150, 0x4),
			("height", 0x154, 0x4),
			("civ_distance", 0x158, 0x4),
			("civ_count", 0x15c, 0x4),
			("tile_count_sqrt", 0x160, 0x4),
			("reserved_map_word", 0x164, 0x4),
			("width", 0x168, 0x4),
			("start_locations", 0x16c, 0x80),
			("seed", 0x1ec, 0x4),
			("wrap_flags", 0x1f0, 0x4),
			("stored_continent_count", 0x230, 0x2),
		]);
	}

	#[test]
	fn coordinates() {
		let map = Civ3World {
			width: 100,
			height: 50,
			wrap_flags: 5,
			..Civ3World::default()
		};
		assert_eq!(map.tile_index(3, 1), 51);
		assert_eq!(map.tile_coords(51, "test"), TileCoords { x: 3, y: 1 });
		// Outside the map, the index keeps its low word.
		assert_eq!(map.tile_index(-1, 0), 0x7fff);
		assert_eq!(map.wrap_x(-2), 98);
		assert_eq!(map.wrap_x(101), 1);
		assert_eq!(map.wrap_y(-1), -1);
		assert!(map.in_bounds(99, 49) && !map.in_bounds(100, 0));
	}
}
