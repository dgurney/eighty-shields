//! The tile's methods, the vtable's slots of the tile and its base but their
//! constructors, resets and records (`map::tile`), and the methods outside
//! the vtable that the road methods and the path search call.
//!
//! The tile and its base are one type, told apart by `vtable`: a slot that
//! the tile overrides is the tile's where the vtable is the tile's, else the
//! base's (`base_` methods), as a call through the vtable finds them. The
//! tile's own flag slots tell the trade network of a road's change, which
//! takes the interface's context, so the base's methods that call them go
//! through `TileCalls`: the context, or the game's state alone where the
//! vtable is the base's (the base's constructor).

use civ3_base::vtable;

use crate::biq::terrain::TerrainInfo;
use crate::biq::worker_job::TerraformImprovement;
use crate::city::City;
use crate::map::{Civ3World, Tile, TileRef, map};
use crate::path_manager::PathManager;
use crate::state::{Cx, GameState, find_city};
use crate::tile::{MapBuildingRef, improvement as tile};

/// No coordinates, for the flag methods: nothing on the map's display to
/// update.
const NOWHERE: i32 = -1;
// The terrain's bits of the terrain flags, its type's and its base's.
const TYPE_BITS: u32 = 0xF000;
const BASE_BITS: u32 = 0x0F00;
const TYPE_SHIFT: u32 = 12;
const BASE_SHIFT: u32 = 8;
// The features of the rivers, of a landmark, a pine forest and a snowcap.
const RIVER_FEATURES: u32 = 0x0F00_0000;
const LANDMARK_FEATURE: u32 = 1 << 29;
const EVERGREEN_FEATURE: u32 = 1 << 21;
const SNOW_FEATURE: u32 = 1 << 20;
// The overlays that a fortress or a barricade, an airfield, a radar tower
// and an outpost keep; each excludes the others, and the last three the
// first two.
const KEEPS_WITH_FORT: u32 = 0x1FFF_FFFF;
const KEEPS_WITH_AIRFIELD: u32 = 0x2FFF_FFEF;
const KEEPS_WITH_RADAR: u32 = 0x4FFF_FFEF;
const KEEPS_WITH_OUTPOST: u32 = 0x8FFF_FFEF;
/// The barbarian tribe that a camp gets [guess: the barbarians'].
const CAMP_TRIBE: i16 = 0x4b;
/// The tiles around (x, y) that the tile's change_terrain redraws: the tile
/// and its first two rings.
const REDRAWN_TILES: i32 = 25;
// The tiles of a city's area, and the overlays a city's yields count:
// roads, railroads, mines and irrigation.
const CITY_AREA_TILES: i32 = 21;
const ROAD_BITS: u32 = Tile::ROAD | Tile::RAILROAD;
const YIELD_OVERLAYS: u32 = Tile::ROAD | Tile::RAILROAD | Tile::MINE | Tile::IRRIGATION;

/// Where the tile's virtual flag slots go: the tile's own through the
/// context, or the base's alone while the base's constructor runs, whose
/// vtable is the base's.
pub trait TileCalls {
	fn gs(&mut self) -> &mut GameState;
	fn set_flags(&mut self, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32);
	fn clear_flags(&mut self, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32);
}

impl TileCalls for Cx<'_> {
	fn gs(&mut self) -> &mut GameState {
		self.gs
	}
	fn set_flags(&mut self, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		Tile::set_flags(self, tile, kind, mask, x, y);
	}
	fn clear_flags(&mut self, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		Tile::clear_flags(self, tile, kind, mask, x, y);
	}
}

/// The base's slots, as the base's constructor reaches them.
pub struct AsBase<'a>(pub &'a mut GameState);

impl TileCalls for AsBase<'_> {
	fn gs(&mut self) -> &mut GameState {
		self.0
	}
	fn set_flags(&mut self, tile: TileRef, kind: i32, mask: u32, _x: i32, _y: i32) {
		Tile::base_set_flags(self.0, tile, kind, mask);
	}
	fn clear_flags(&mut self, tile: TileRef, kind: i32, mask: u32, _x: i32, _y: i32) {
		Tile::base_clear_flags(self.0, tile, kind, mask);
	}
}

/// A has_ method of the overlays: a bit of overlays(player).
fn overlay_bit(tile: &Tile, player: u32, bit: u32) -> bool {
	tile.overlays(player) & bit != 0
}
fn feature_bit(tile: &Tile, bit: u32) -> bool {
	tile.features() & bit != 0
}

fn put_flags<C: TileCalls + ?Sized>(c: &mut C, tile: TileRef, kind: usize, mask: u32) {
	c.set_flags(tile, kind as i32, mask, NOWHERE, NOWHERE);
}
fn drop_flags<C: TileCalls + ?Sized>(c: &mut C, tile: TileRef, kind: usize, mask: u32) {
	c.clear_flags(tile, kind as i32, mask, NOWHERE, NOWHERE);
}

/// The trade network told of a road's change at (x, y) [guess: it updates
/// the routes there].
fn road_changed(cx: &mut Cx<'_>, x: i32, y: i32) {
	PathManager::modify_road_net(cx, x, y);
}

/// The city whose area the tile is in, recomputed, and its method 0x38.
fn recompute_area(gs: &mut GameState, tile: TileRef) {
	let Some(city) = find_city(gs, i32::from(gs.tiles[tile].city_area)) else {
		return;
	};
	City::city_yield(gs, city);
	City::ai_employ_citizens(gs, city, false);
}

/// The owner of the object with the id in a list of the colonies, airbases,
/// radar towers or outposts, or -1.
fn satellite_owner_in(
	gs: &GameState,
	list: &crate::trash_array::TrashArray<MapBuildingRef>,
	id: i16,
) -> i32 {
	list.object(i32::from(id))
		.map_or(-1, |b| i32::from(gs.map_buildings[b].owner()))
}

/// The TERR record used for worker jobs and pollution, by the map's
/// record lookup, whose class the original reads before it asks for the
/// terrain. A tile's terrain is one of the scenario's records: the BIQ's
/// and the save's tile readers refuse others, and the setters take the
/// game's own types.
fn terrain_record<'a>(gs: &'a GameState, tile: &Tile) -> &'a TerrainInfo {
	let lookup = gs.scenario.map.capture_scenario_record();
	let record = lookup.index(gs, TerrainInfo::TAG, tile.terrain_type());
	crate::state::scenario::terrain(gs, record.expect("the map's record lookup's terrain"))
}

fn or_base(tile: &Tile, r#type: i32) -> i32 {
	if r#type == Tile::ANY {
		tile.base_terrain()
	} else {
		r#type
	}
}

/// A value of the terrain's TERR record, or for a landmark tile its
/// landmark's; the original reads the landmark's through the record's
/// getter. The terrain is one of the scenario's records, as
/// terrain_record's.
fn terrain_value(
	gs: &GameState,
	tile: &Tile,
	plain: fn(&TerrainInfo) -> i32,
	landmark: fn(&TerrainInfo) -> i32,
) -> i32 {
	let is_landmark = tile.is_landmark() != 0;
	let rec = crate::state::scenario::terrain(gs, tile.terrain_type());
	if is_landmark {
		landmark(rec)
	} else {
		plain(rec)
	}
}

// The base's methods that reach the flag slots, by where those go.

pub(crate) fn set_land_base_in<C: TileCalls + ?Sized>(c: &mut C, tile: TileRef, r#type: i32) {
	drop_flags(c, tile, Tile::TERRAIN, BASE_BITS);
	let base = if r#type < Tile::FLOOD_PLAIN {
		(r#type as u32) << BASE_SHIFT
	} else {
		(Tile::GRASSLAND as u32) << BASE_SHIFT
	};
	put_flags(c, tile, Tile::TERRAIN, base);
}

pub(crate) fn set_water_base_in<C: TileCalls + ?Sized>(c: &mut C, tile: TileRef, r#type: i32) {
	drop_flags(c, tile, Tile::TERRAIN, BASE_BITS);
	let base = if r#type < Tile::COAST {
		Tile::COAST
	} else if r#type >= Tile::ANY {
		Tile::OCEAN
	} else {
		r#type
	};
	put_flags(c, tile, Tile::TERRAIN, (base as u32) << BASE_SHIFT);
}

pub(crate) fn set_terrain_in<C: TileCalls + ?Sized>(c: &mut C, tile: TileRef, r#type: i32) {
	drop_flags(c, tile, Tile::TERRAIN, TYPE_BITS);
	let r#type = or_base(&c.gs().tiles[tile], r#type);
	put_flags(c, tile, Tile::TERRAIN, (r#type as u32) << TYPE_SHIFT);
}

fn reset_river_in<C: TileCalls + ?Sized>(c: &mut C, tile: TileRef) {
	c.gs().tiles[tile].rivers = 0;
	drop_flags(c, tile, Tile::FEATURES, RIVER_FEATURES);
	if c.gs().tiles[tile].terrain_type() == Tile::FLOOD_PLAIN {
		set_terrain_in(c, tile, Tile::DESERT);
	}
}

/// A desert with a river is a flood plain on a desert. Land types below a
/// flood plain are their own base, a flood plain's is desert, a forest keeps
/// a land base other than desert and the others are on grassland; water is
/// on its own base. The base map's call to tell its display of the change
/// does nothing.
pub(crate) fn base_change_terrain_in<C: TileCalls + ?Sized>(c: &mut C, tile: TileRef, r#type: i32) {
	if r#type == Tile::DESERT && c.gs().tiles[tile].has_river() {
		set_terrain_in(c, tile, Tile::FLOOD_PLAIN);
		set_land_base_in(c, tile, r#type);
	} else {
		set_terrain_in(c, tile, r#type);
		if r#type < Tile::FLOOD_PLAIN {
			set_land_base_in(c, tile, r#type);
		} else if r#type < Tile::COAST {
			if r#type == Tile::FOREST {
				let base = c.gs().tiles[tile].base_terrain();
				if base >= Tile::COAST || base == Tile::DESERT {
					set_land_base_in(c, tile, Tile::GRASSLAND);
				}
			} else {
				let base = if r#type == Tile::FLOOD_PLAIN {
					Tile::DESERT
				} else {
					Tile::GRASSLAND
				};
				set_land_base_in(c, tile, base);
			}
		} else {
			set_water_base_in(c, tile, r#type);
		}
	}
}

/// The old format's terrain types are mapped in the order coast, volcano and
/// marsh, each test of the type it has after the one before.
pub(crate) fn convert_old_bit_data_in<C: TileCalls + ?Sized>(
	c: &mut C,
	tile: TileRef,
	old_format: bool,
) {
	let version = c.gs().tiles[tile].version;
	if version < 5 {
		c.gs().tiles[tile].volcano_state = 0;
	}
	if old_format || version < 4 {
		let old = c.gs().tiles[tile].old_flags;
		c.gs().tiles[tile].flags[Tile::OVERLAYS] = old & 0xE000_00FF;
		c.gs().tiles[tile].flags[Tile::TERRAIN] = old & 0x0000_FF00;
		if old_format {
			c.gs().tiles[tile].flags[Tile::FEATURES] = old & 0x5FFF_0000;
			if c.gs().tiles[tile].terrain_type() == Tile::COAST {
				set_water_base_in(c, tile, Tile::OCEAN);
				set_terrain_in(c, tile, Tile::OCEAN);
			}
			if c.gs().tiles[tile].terrain_type() == Tile::VOLCANO {
				set_water_base_in(c, tile, Tile::SEA);
				set_terrain_in(c, tile, Tile::SEA);
			}
			if c.gs().tiles[tile].terrain_type() == Tile::MARSH {
				set_water_base_in(c, tile, Tile::GRASSLAND);
				set_terrain_in(c, tile, Tile::COAST);
			}
		} else {
			c.gs().tiles[tile].flags[Tile::FEATURES] = old & 0x5FFF_8000;
		}
	}
	c.gs().tiles[tile].version = Tile::CURRENT_VERSION;
}

impl Tile {
	/// Whether the vtable is the tile's, whose slots override the base's.
	fn is_civ3_tile(&self) -> bool {
		self.vtable == vtable!(TILE_VTABLE)
	}

	/// The rivers' bits of `mask` cleared, and reset_river once none is left.
	pub fn clear_rivers(cx: &mut Cx<'_>, tile: TileRef, mask: u8) {
		let tile_data = &mut cx.gs.tiles[tile];
		tile_data.rivers &= !mask;
		if tile_data.rivers == 0 {
			Tile::reset_river(cx, tile);
		}
	}

	pub fn set_art_vert(&mut self, v: i32) {
		self.art_vert = v;
	}

	/// Rivers added, and a desert made a flood plain.
	pub fn add_rivers(cx: &mut Cx<'_>, tile: TileRef, mask: u8) {
		let tile_data = &mut cx.gs.tiles[tile];
		tile_data.rivers |= mask;
		if tile_data.terrain_type() == Tile::DESERT {
			Tile::set_terrain(cx, tile, Tile::FLOOD_PLAIN);
		}
	}

	/// Bits 8 to 11 of the terrain.
	pub fn base_terrain(&self) -> i32 {
		(self.terrain_bits() >> BASE_SHIFT & 0xF) as i32
	}

	/// Clearing a road clears the railroad too. `kind` is one of the three
	/// flags' (Tile::overlays, terrain, features), which every caller passes
	/// as a constant.
	pub fn base_clear_flags(gs: &mut GameState, tile: TileRef, kind: i32, mask: u32) {
		let f = &mut gs.tiles[tile].flags[kind as usize];
		*f &= !mask;
		if kind == Tile::OVERLAYS as i32 && mask & Tile::ROAD != 0 {
			*f &= !Tile::RAILROAD;
		}
	}

	pub fn art_vert(&self) -> i32 {
		self.art_vert
	}

	/// The renderer forwards the whole result to the camp slot
	/// (Civ3Painter::draw_buildings).
	pub fn barbarian_camp_id(&self) -> u32 {
		i32::from(self.barbarian_camp_id) as u32
	}

	pub fn satellite_index(&self) -> i16 {
		self.satellite_index
	}

	/// city_dword forwards the upper bytes with its answer in al (ai_units).
	pub fn city_index(&self) -> u32 {
		i32::from(self.city_index) as u32
	}

	pub fn features(&self) -> u32 {
		self.flags[Tile::FEATURES]
	}

	pub fn continent(&self) -> i16 {
		self.continent
	}

	pub fn base_get_overlays(&self) -> u32 {
		self.flags[Tile::OVERLAYS]
	}

	pub fn rivers(&self) -> u8 {
		self.rivers
	}

	pub fn territory(&self) -> u8 {
		self.territory
	}

	pub fn ruins(&self) -> i32 {
		self.ruins
	}

	pub fn volcano_state(&self) -> i32 {
		self.volcano_state
	}

	pub fn victory_location(&self) -> i16 {
		self.victory_location
	}

	pub fn has_airfield(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::AIRFIELD)
	}

	/// building is not -1.
	pub fn has_satellite(&self) -> bool {
		self.satellite_index() != -1
	}

	pub fn has_barbarian_camp(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::CAMP)
	}

	pub fn is_initially_revealed(&self) -> bool {
		feature_bit(self, Tile::INITIALLY_REVEALED)
	}

	pub fn has_bonus_shield(&self) -> bool {
		feature_bit(self, Tile::BONUS_SHIELD)
	}

	pub fn has_start_location(&self) -> bool {
		feature_bit(self, Tile::START_LOCATION)
	}

	pub fn has_fortress(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::FORTRESS)
	}

	pub fn has_goody_hut(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::GOODY_HUT)
	}

	pub fn has_irrigation(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::IRRIGATION)
	}

	pub fn has_mine(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::MINE)
	}

	pub fn can_be_cleaned_up(&self, player: u32) -> bool {
		self.has_pollution(player) || self.has_craters(player)
	}

	pub fn has_radar(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::RADAR)
	}

	pub fn base_has_railroad(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::RAILROAD)
	}

	pub fn has_river(&self) -> bool {
		self.rivers() != 0
	}

	pub fn has_outpost(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::OUTPOST)
	}

	pub fn has_barricade(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::BARRICADE)
	}

	pub fn has_craters(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::CRATERS)
	}

	pub fn has_pollution(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::POLLUTION)
	}

	pub fn base_has_road(&self, player: u32) -> bool {
		overlay_bit(self, player, Tile::ROAD)
	}

	pub fn has_victory_location(&self) -> bool {
		self.victory_location() != -1
	}

	/// Bit 23 of the features: a tile without which its landmass would fall
	/// apart (Civ3World::find_choke_points), which the AI asks of city sites and its
	/// ships and units.
	pub fn is_chokepoint(&self) -> bool {
		feature_bit(self, 1 << 23)
	}

	pub fn is_hills_or_mountains(&self) -> bool {
		let t = self.terrain_type();
		t == Tile::HILLS || t == Tile::MOUNTAINS
	}

	pub fn is_landmark(&self) -> u32 {
		u32::from(feature_bit(self, LANDMARK_FEATURE))
	}

	pub fn is_evergreen_forest(&self) -> bool {
		self.terrain_type() == Tile::FOREST && feature_bit(self, EVERGREEN_FEATURE)
	}

	pub fn is_snowy_mountain(&self) -> bool {
		self.terrain_type() == Tile::MOUNTAINS && feature_bit(self, SNOW_FEATURE)
	}

	pub fn is_water(&self) -> bool {
		let t = self.terrain_type();
		(Tile::COAST..Tile::ANY).contains(&t)
	}

	/// No rivers nor their features, and a flood plain made desert.
	pub fn reset_river(cx: &mut Cx<'_>, tile: TileRef) {
		reset_river_in(cx, tile);
	}

	/// The base's scalar deleting destructor, whose destructor is the
	/// class's own, and where `free` the tile freed.
	pub fn delete_base(gs: &mut GameState, tile: TileRef, free: bool) {
		gs.tiles[tile].vtable = vtable!(TILE_BASE_VTABLE);
		if free {
			gs.tiles.remove(tile);
		}
	}

	pub fn set_barbarian_camp_id(&mut self, v: i16) {
		self.barbarian_camp_id = v;
	}

	/// A building that is not -1 sets ruins to 0 too.
	pub fn set_satellite_index(&mut self, v: i16) {
		if v != -1 {
			self.ruins = 0;
		}
		self.satellite_index = v;
	}

	/// A city that is not -1 sets ruins to 0 too.
	pub fn set_city_index(&mut self, v: i16) {
		if v != -1 {
			self.ruins = 0;
		}
		self.city_index = v;
	}

	/// Setting an overlay sets or clears those it goes with or excludes.
	/// `kind` is one of the three flags', as base_clear_flags's.
	pub fn base_set_flags(gs: &mut GameState, tile: TileRef, kind: i32, mask: u32) {
		let tile_data = &mut gs.tiles[tile];
		let f = &mut tile_data.flags[kind as usize];
		*f |= mask;
		if kind != Tile::OVERLAYS as i32 {
			return;
		}
		if mask & Tile::RAILROAD != 0 {
			*f |= Tile::ROAD;
		}
		if mask & Tile::MINE != 0 {
			*f &= !Tile::IRRIGATION;
		}
		if mask & Tile::IRRIGATION != 0 {
			*f &= !Tile::MINE;
		}
		if mask & (Tile::FORTRESS | Tile::BARRICADE) != 0 {
			*f &= KEEPS_WITH_FORT;
		}
		if mask & Tile::AIRFIELD != 0 {
			*f &= KEEPS_WITH_AIRFIELD;
		}
		if mask & Tile::RADAR != 0 {
			*f &= KEEPS_WITH_RADAR;
		}
		if mask & Tile::OUTPOST != 0 {
			*f &= KEEPS_WITH_OUTPOST;
		}
		if mask & Tile::CAMP != 0 {
			if let Some(camps) = &mut gs.upkeep_camps {
				camps.take();
			}
			tile_data.ruins = 0;
		}
		if mask & Tile::GOODY_HUT != 0 {
			tile_data.ruins = 0;
		}
	}

	/// The base terrain: `type` where it is land below a flood plain, else
	/// grassland.
	pub fn set_land_base(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		set_land_base_in(cx, tile, r#type);
	}

	pub fn set_landmark(&mut self, v: bool) {
		let features = self.flags[Tile::FEATURES];
		self.flags[Tile::FEATURES] = if v {
			features | LANDMARK_FEATURE
		} else {
			features & !LANDMARK_FEATURE
		};
	}

	pub fn set_continent(&mut self, v: i16) {
		self.continent = v;
	}

	pub fn base_set_resource(gs: &mut GameState, tile: TileRef, v: i32) {
		gs.tiles[tile].resource = v;
	}

	/// set_version stores 0 for any value outside 2..4.
	pub fn set_version(&mut self, v: i32) {
		self.version = if (2..=4).contains(&v) { v as i8 } else { 0 };
	}

	/// The terrain type, or the base terrain for Tile::any.
	pub fn set_terrain(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		set_terrain_in(cx, tile, r#type);
	}

	pub fn set_territory(&mut self, player: u8) {
		self.territory = player;
	}

	pub fn set_stack_index(&mut self, v: i32) {
		self.stack_index = v;
	}

	pub fn set_ruins(&mut self, v: i32) {
		self.ruins = v;
	}

	pub fn set_volcano_state(&mut self, v: i32) {
		self.volcano_state = v;
	}

	pub fn set_victory_location(&mut self, v: i16) {
		self.victory_location = v;
	}

	/// The base terrain: a water type, else coast below it and ocean above.
	pub fn set_water_base(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		set_water_base_in(cx, tile, r#type);
	}

	pub fn terrain_bits(&self) -> u32 {
		self.flags[Tile::TERRAIN]
	}

	/// Resolve the TERR worker job through the map's job table. A job that
	/// restores the base terrain depends on the tile beneath the overlay.
	///
	/// A job past the map's 13, which an edited TERR record gives, is none
	/// as -1 is, where the original reads past the map's jobs.
	pub fn terrain_after_worker_job(&self, gs: &GameState) -> i32 {
		let job = terrain_record(gs, self).worker_job;
		if job == -1 {
			return -1;
		}
		let Some(job) = gs.scenario.map.jobs.get(job as u32 as usize) else {
			return -1;
		};
		or_base(self, job.terrain_change_to)
	}

	/// Its pollution's terrain (TERR pollution_effect), as the record has it.
	pub fn terrain_after_pollution(&self, gs: &GameState) -> i32 {
		or_base(self, terrain_record(gs, self).pollution_effect)
	}

	/// Bits 12 to 15 of the terrain.
	pub fn terrain_type(&self) -> i32 {
		(self.terrain_bits() >> TYPE_SHIFT & 0xF) as i32
	}

	/// After reading a record of an older version (a scenario's old format with
	/// `old_format`): flags split from old_flags, the terrain types of the old
	/// format mapped to today's, and the version today's.
	pub fn convert_old_bit_data(cx: &mut Cx<'_>, tile: TileRef, old_format: bool) {
		convert_old_bit_data_in(cx, tile, old_format);
	}

	pub fn has_valid_terrain(&self, terrain_count: i32) -> bool {
		let limit = terrain_count.min(Tile::ANY);
		self.terrain_type() < limit && self.base_terrain() < limit
	}

	/// The owner of the building on it, or -1: the list of the building's
	/// kind, by the first of its has_ methods that is true; has_colony asks
	/// them again.
	pub fn satellite_owner(&self, gs: &GameState) -> i32 {
		// The base's own answers -1.
		if !self.is_civ3_tile() || !self.has_satellite() {
			return -1;
		}
		let id = self.satellite_index();
		if self.has_airfield(0) {
			return satellite_owner_in(gs, &gs.airbase_list, id);
		}
		if self.has_radar(0) {
			return satellite_owner_in(gs, &gs.radar_tower_list, id);
		}
		if self.has_outpost(0) {
			return satellite_owner_in(gs, &gs.outpost_list, id);
		}
		if self.has_colony() {
			satellite_owner_in(gs, &gs.colony_list, id)
		} else {
			-1
		}
	}

	/// The owner of the city on it, or -1; the base's own answers -1.
	pub fn city_owner(&self, gs: &GameState) -> i32 {
		let id = i32::from(self.city_index() as i16);
		if !self.is_civ3_tile() || id == -1 {
			return -1;
		}
		find_city(gs, id).map_or(-1, |city| i32::from(gs.cities[city].owner))
	}

	/// The base's, then for a road of the overlays the trade network told at
	/// (x, y), for the overlays the yields count the city whose area it is in
	/// recomputed, and for pollution, at (x, y) on the map, the cities of the
	/// tiles around recomputed.
	pub fn clear_flags(cx: &mut Cx<'_>, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		if !cx.gs.tiles[tile].is_civ3_tile() {
			return Tile::base_clear_flags(cx.gs, tile, kind, mask);
		}
		let road_removed = kind == Tile::OVERLAYS as i32
			&& mask & ROAD_BITS != 0
			&& cx.gs.tiles[tile].overlays(0) & Tile::ROAD != 0;
		Tile::base_clear_flags(cx.gs, tile, kind, mask);
		if road_removed && cx.gs.scenario.map.in_bounds(x, y) {
			road_changed(cx, x, y);
		}
		if mask & YIELD_OVERLAYS != 0 {
			recompute_area(cx.gs, tile);
		}
		if mask & Tile::POLLUTION == 0 || !cx.gs.scenario.map.in_bounds(x, y) {
			return;
		}
		for n in 1..CITY_AREA_TILES {
			let (dx, dy) = map::neighbor_offset(n);
			let map = &cx.gs.scenario.map;
			let nx = map.wrap_x(dx + x);
			let ny = map.wrap_y(dy + y);
			if !map.in_bounds(nx, ny) {
				continue;
			}
			let Some(city) = map::city_at(cx.gs, nx, ny) else {
				continue;
			};
			City::city_yield(cx.gs, city);
			City::ai_employ_citizens(cx.gs, city, false);
		}
	}

	/// What the player knows of the overlays: the base's for player 0 or
	/// one who sees it now, else the low byte the player last saw. The
	/// player's bit is taken modulo 32, as `shl` takes it, and so is the
	/// byte it last saw, which the original reads past the 32 for a player
	/// of 32 or more (a player's id from a save's LEAD record,
	/// `crate::ai::player_ai`'s overlays(p->id)).
	pub fn overlays(&self, player: u32) -> u32 {
		if !self.is_civ3_tile() {
			return self.base_get_overlays();
		}
		let p = player as u8;
		let seen = self.visible_by_recon | self.visible[2] | self.visible[1] | self.visible[0];
		if p != 0 && seen & (1u32 << (p & 31)) == 0 {
			return u32::from(self.seen_overlays[(p & 31) as usize]);
		}
		self.base_get_overlays()
	}

	/// None on a city's or a colony's tile whose owner lacks the tech of the
	/// railroad's worker job; otherwise the base's.
	pub fn has_railroad(&self, gs: &GameState, player: u32) -> bool {
		if self.is_civ3_tile() && !self.owner_has_job_tech(gs, TerraformImprovement::RAILROAD) {
			return false;
		}
		self.base_has_railroad(player)
	}

	/// None on a city's or a colony's tile whose owner lacks the tech of the
	/// road's worker job; otherwise the base's.
	pub fn has_road(&self, gs: &GameState, player: u32) -> bool {
		if self.is_civ3_tile() && !self.owner_has_job_tech(gs, TerraformImprovement::ROAD) {
			return false;
		}
		self.base_has_road(player)
	}

	/// The tile's road and railroad: false where the owner of the city or
	/// colony on it lacks the tech of the worker job.
	fn owner_has_job_tech(&self, gs: &GameState, job: i32) -> bool {
		let owner = if self.has_city() {
			self.city_owner(gs)
		} else if self.has_colony() {
			self.satellite_owner(gs)
		} else {
			-1
		};
		if owner == -1 {
			return true;
		}
		// A scenario without the job's TFRM record (an edited one of fewer
		// records, or none) asks no tech for it, where the original reads
		// past its records or through null.
		let Some(job) = gs
			.scenario
			.worker_jobs
			.as_ref()
			.and_then(|jobs| jobs.get(job as u32 as usize))
		else {
			return true;
		};
		crate::player::Leader::has_tech(gs, owner, job.required_tech)
	}

	/// The tile's scalar deleting destructor: its destructor, and where
	/// `free` the tile freed.
	pub fn delete(cx: &mut Cx<'_>, tile: TileRef, free: bool) {
		Tile::destroy(cx, tile);
		if free {
			cx.gs.tiles.remove(tile);
		}
	}

	/// A road added for player 0 (kind 0, the road's or the railroad's bit)
	/// tells the trade network at (x, y); a change of the overlays that the
	/// yields count recomputes the city whose area the tile is in, and of
	/// pollution the city there stops working the tile once it is polluted.
	pub fn set_flags(cx: &mut Cx<'_>, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		if !cx.gs.tiles[tile].is_civ3_tile() {
			return Tile::base_set_flags(cx.gs, tile, kind, mask);
		}
		let road_added = kind == Tile::OVERLAYS as i32
			&& mask & ROAD_BITS != 0
			&& cx.gs.tiles[tile].overlays(0) & Tile::ROAD == 0;
		Tile::base_set_flags(cx.gs, tile, kind, mask);
		if road_added && cx.gs.scenario.map.in_bounds(x, y) {
			road_changed(cx, x, y);
		}
		if mask & YIELD_OVERLAYS != 0 {
			recompute_area(cx.gs, tile);
		}
		if mask & Tile::POLLUTION == 0 || !cx.gs.scenario.map.in_bounds(x, y) {
			return;
		}
		let gs = &mut *cx.gs;
		let Some(city) = find_city(gs, i32::from(gs.tiles[tile].city_area)) else {
			return;
		};
		City::city_yield(gs, city);
		let (cx_, cy) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
		let n = gs
			.scenario
			.map
			.neighbor_index(cx_, cy, x, y, CITY_AREA_TILES);
		City::remove_working_tile(gs, city, n);
		City::ai_employ_citizens(gs, city, false);
	}

	/// The base's, then the city whose area it is in recomputed.
	pub fn set_resource(gs: &mut GameState, tile: TileRef, v: i32) {
		if !gs.tiles[tile].is_civ3_tile() {
			return Tile::base_set_resource(gs, tile, v);
		}
		Tile::base_set_resource(gs, tile, v);
		recompute_area(gs, tile);
	}

	/// The base's, then the city whose area it is in recomputed and the map's
	/// tiles around (x, y) redrawn: those of neighbor_offset, wrapped once
	/// where the map wraps.
	pub fn change_terrain(cx: &mut Cx<'_>, tile: TileRef, r#type: i32, x: i32, y: i32) {
		let is_civ3_tile = cx.gs.tiles[tile].is_civ3_tile();
		base_change_terrain_in(cx, tile, r#type);
		if !is_civ3_tile {
			return;
		}
		let gs = &mut *cx.gs;
		if let Some(city) = find_city(gs, i32::from(gs.tiles[tile].city_area)) {
			City::city_yield(gs, city);
			City::ai_employ_citizens(gs, city, false);
		}
		if !gs.scenario.map.in_bounds(x, y) {
			return;
		}
		for n in 0..REDRAWN_TILES {
			let (dx, dy) = map::neighbor_offset(n);
			let map = &gs.scenario.map;
			let (nx, ny) = (map.wrap_x(dx + x), map.wrap_y(dy + y));
			if map.in_bounds(nx, ny) {
				Civ3World::refresh_tile(gs, nx, ny);
			}
		}
	}

	/// Tile record versions 2 through 4 are valid. Other versions read as 0.
	pub fn version(&self) -> i32 {
		let v = self.version;
		if (2..=4).contains(&v) {
			i32::from(v)
		} else {
			0
		}
	}

	pub fn has_valid_version(&self) -> bool {
		(2..=4).contains(&self.version)
	}

	/// Whether it has the improvement (unsigned: none above craters), for
	/// player 0. The original inlines has_colony for the colony.
	pub fn has_overlay(&self, gs: &GameState, which: u32) -> bool {
		let t = self;
		match which as i32 {
			tile::RIVER => t.has_river() || t.features() & RIVER_FEATURES != 0,
			tile::GOODY_HUT => t.has_goody_hut(0),
			tile::CAMP => t.has_barbarian_camp(0),
			tile::FORTRESS => t.has_fortress(0),
			tile::IRRIGATION => t.has_irrigation(0),
			tile::MINE => t.has_mine(0),
			tile::RAILROAD => t.has_railroad(gs, 0),
			tile::ROAD => t.has_road(gs, 0),
			tile::POLLUTION => t.has_pollution(0),
			tile::START_LOCATION => t.has_start_location(),
			tile::COLONY => {
				t.satellite_index() != -1
					&& !t.has_airfield(0)
					&& !t.has_radar(0)
					&& !t.has_outpost(0)
			}
			tile::AIRFIELD => t.has_airfield(0),
			tile::RADAR => t.has_radar(0),
			tile::OUTPOST => t.has_outpost(0),
			tile::BARRICADE => t.has_barricade(0),
			tile::VICTORY_LOCATION => t.has_victory_location(),
			tile::RUINS => t.ruins() != 0,
			tile::CRATERS => t.has_craters(0),
			_ => false,
		}
	}

	/// An improvement added through the flag methods.
	pub fn add_overlay(c: &mut Cx<'_>, tile: TileRef, which: u32) {
		match which as i32 {
			tile::GOODY_HUT => put_flags(c, tile, Tile::OVERLAYS, Tile::GOODY_HUT),
			tile::CAMP => {
				put_flags(c, tile, Tile::OVERLAYS, Tile::CAMP);
				c.gs.tiles[tile].set_barbarian_camp_id(CAMP_TRIBE);
			}
			tile::FORTRESS => put_flags(c, tile, Tile::OVERLAYS, Tile::FORTRESS),
			tile::IRRIGATION => put_flags(c, tile, Tile::OVERLAYS, Tile::IRRIGATION),
			tile::MINE => put_flags(c, tile, Tile::OVERLAYS, Tile::MINE),
			tile::RAILROAD => put_flags(c, tile, Tile::OVERLAYS, Tile::RAILROAD),
			tile::ROAD => put_flags(c, tile, Tile::OVERLAYS, Tile::ROAD),
			tile::POLLUTION => put_flags(c, tile, Tile::OVERLAYS, Tile::POLLUTION),
			tile::START_LOCATION => put_flags(c, tile, Tile::FEATURES, Tile::START_LOCATION),
			tile::BARRICADE => put_flags(c, tile, Tile::OVERLAYS, Tile::BARRICADE),
			tile::RUINS => c.gs.tiles[tile].set_ruins(1),
			tile::CRATERS => put_flags(c, tile, Tile::OVERLAYS, Tile::CRATERS),
			_ => {}
		}
	}

	/// An improvement removed through the flag methods.
	pub fn remove_overlay(c: &mut Cx<'_>, tile: TileRef, which: u32) {
		match which as i32 {
			tile::RIVER => Tile::reset_river(c, tile),
			tile::GOODY_HUT => drop_flags(c, tile, Tile::OVERLAYS, Tile::GOODY_HUT),
			tile::CAMP => {
				drop_flags(c, tile, Tile::OVERLAYS, Tile::CAMP);
				c.gs.tiles[tile].set_barbarian_camp_id(-1);
			}
			tile::FORTRESS => drop_flags(c, tile, Tile::OVERLAYS, Tile::FORTRESS),
			tile::IRRIGATION => drop_flags(c, tile, Tile::OVERLAYS, Tile::IRRIGATION),
			tile::MINE => drop_flags(c, tile, Tile::OVERLAYS, Tile::MINE),
			tile::RAILROAD => drop_flags(c, tile, Tile::OVERLAYS, Tile::RAILROAD),
			tile::ROAD => drop_flags(c, tile, Tile::OVERLAYS, Tile::ROAD),
			tile::POLLUTION => drop_flags(c, tile, Tile::OVERLAYS, Tile::POLLUTION),
			tile::START_LOCATION => drop_flags(c, tile, Tile::FEATURES, Tile::START_LOCATION),
			tile::COLONY => c.gs.tiles[tile].set_satellite_index(-1),
			tile::AIRFIELD => {
				c.gs.tiles[tile].set_satellite_index(-1);
				drop_flags(c, tile, Tile::OVERLAYS, Tile::AIRFIELD);
			}
			tile::RADAR => {
				c.gs.tiles[tile].set_satellite_index(-1);
				drop_flags(c, tile, Tile::OVERLAYS, Tile::RADAR);
			}
			tile::OUTPOST => {
				c.gs.tiles[tile].set_satellite_index(-1);
				drop_flags(c, tile, Tile::OVERLAYS, Tile::OUTPOST);
			}
			tile::BARRICADE => drop_flags(c, tile, Tile::OVERLAYS, Tile::BARRICADE),
			tile::VICTORY_LOCATION => c.gs.tiles[tile].set_victory_location(-1),
			tile::RUINS => c.gs.tiles[tile].set_ruins(0),
			tile::CRATERS => drop_flags(c, tile, Tile::OVERLAYS, Tile::CRATERS),
			_ => {}
		}
	}

	/// city is not -1.
	pub fn has_city(&self) -> bool {
		self.city_index() as i16 != -1
	}

	/// unit is not -1.
	pub fn has_units(&self) -> bool {
		self.stack_index() != -1
	}

	/// A building that is not an airfield, a radar tower or an outpost.
	pub fn has_colony(&self) -> bool {
		self.satellite_index() != -1
			&& !self.has_airfield(0)
			&& !self.has_radar(0)
			&& !self.has_outpost(0)
	}

	/// Of its terrain's TERR record, or of the record's landmark for a
	/// landmark.
	pub fn irrigation_bonus(&self, gs: &GameState) -> i32 {
		terrain_value(
			gs,
			self,
			|r| r.irrigation_bonus,
			|r| r.landmark_irrigation_bonus,
		)
	}

	pub fn movement_cost(&self, gs: &GameState) -> i32 {
		terrain_value(gs, self, |r| r.movement_cost, |r| r.landmark_movement_cost)
	}

	pub fn defence_bonus(&self, gs: &GameState) -> i32 {
		terrain_value(gs, self, |r| r.defence_bonus, |r| r.landmark_defence_bonus)
	}

	pub fn mining_bonus(&self, gs: &GameState) -> i32 {
		terrain_value(gs, self, |r| r.mining_bonus, |r| r.landmark_mining_bonus)
	}

	pub fn road_bonus(&self, gs: &GameState) -> i32 {
		terrain_value(gs, self, |r| r.road_bonus, |r| r.landmark_road_bonus)
	}

	/// Its resource, or -1 where it has none or the player lacks the resource's
	/// tech. The resource field read, not asked of the tile.
	///
	/// A resource past the scenario's GOOD records, which an edited save's
	/// or scenario's tile gives, is none, where the original reads past
	/// them.
	pub fn resource_visible_to(&self, gs: &GameState, player: i32) -> i32 {
		if self.resource == -1 {
			return -1;
		}
		let Some(resource) = gs
			.scenario
			.resources
			.as_ref()
			.and_then(|goods| goods.get(self.resource as u32 as usize))
		else {
			return -1;
		};
		let tech = resource.required_tech;
		if !crate::player::player_queries::viewer_has_tech(gs, player, tech) {
			return -1;
		}
		self.resource
	}

	/// The food of its terrain alone, as the bonuses are.
	pub fn base_food(&self, gs: &GameState) -> i32 {
		terrain_value(gs, self, |r| r.food, |r| r.landmark_food)
	}

	pub fn base_shields(&self, gs: &GameState) -> i32 {
		terrain_value(gs, self, |r| r.shields, |r| r.landmark_shields)
	}

	pub fn base_commerce(&self, gs: &GameState) -> i32 {
		terrain_value(gs, self, |r| r.commerce, |r| r.landmark_commerce)
	}

	/// Whether its city is the one the player's target_city_by_landmass holds for its
	/// landmass. The original indexes the players' target_city_by_landmass from the first
	/// player's, unchecked, and asks for the landmass before the city.
	///
	/// A player past the 32 (a unit's owner from an edited save) or a
	/// landmass past the player's array (a tile's from an edited save, or a
	/// player without the array) holds no city, where the original reads
	/// past the players or the array.
	pub fn is_offensive_target(&self, gs: &GameState, player: i32) -> bool {
		if !self.has_city() {
			return false;
		}
		let land = i32::from(self.continent());
		let Some(held) = gs
			.players
			.get(player as u32 as usize)
			.and_then(|p| p.target_city_by_landmass.as_ref())
			.and_then(|cities| cities.get(land as u32 as usize))
		else {
			return false;
		};
		i32::from(self.city_index() as i16) == *held
	}

	/// Whether it has a road that the player may use: one outside the territory
	/// of a player at war with them. The original indexes the players' at_war
	/// from the first player's.
	pub fn is_trade_road(&self, gs: &GameState, player: u8) -> bool {
		if !self.has_road(gs, 0) {
			return false;
		}
		if player == 0 {
			return true;
		}
		if self.territory() == 0 {
			return true;
		}
		let owner = self.territory();
		// The player is one the path search and the trade network index the
		// players with before they ask. A territory past the 32 players, an
		// edited save's tile's, is of no player at war, where the original
		// reads past at_war into the player's next fields.
		if u32::from(owner) >= crate::player::Leader::COUNT {
			return true;
		}
		!gs.players[player as usize].is_at_war_with(u32::from(owner))
	}

	/// The scalar deleting destructor of the tile whose record it is (the
	/// record's vtable's slot 0): the tile's or its base's, by its vtable.
	pub fn io_delete_this(cx: &mut Cx<'_>, tile: TileRef, free: bool) {
		if cx.gs.tiles[tile].is_civ3_tile() {
			Tile::delete(cx, tile, free);
		} else {
			Tile::delete_base(cx.gs, tile, free);
		}
	}
}
