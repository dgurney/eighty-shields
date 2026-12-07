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

use crate::biq::terrain::Terrain;
use crate::biq::worker_job::WorkerJob;
use crate::city::City;
use crate::map::{Map, Tile, TileRef, map};
use crate::state::{Cx, GameState, find_city};
use crate::tile::{MapBuildingRef, improvement as tile};
use crate::trade_net::TradeNet;

/// No coordinates, for the flag methods: nothing on the map's display to
/// update.
const NOWHERE: u32 = 0xFFFF_FFFF;
// The terrain's bits of the terrain flags, its type's and its base's.
const TYPE_BITS: u32 = 0xF000;
const BASE_BITS: u32 = 0x0F00;
const TYPE_SHIFT: u32 = 12;
const BASE_SHIFT: u32 = 8;
// The features of the rivers, of a landmark, a pine forest and a snowcap.
const RIVER_FEATURES: u32 = 0x0F00_0000;
const LANDMARK_FEATURE: u32 = 1 << 29;
const PINE_FEATURE: u32 = 1 << 21;
const SNOW_FEATURE: u32 = 1 << 20;
const FEATURE_19_BIT: u32 = 1 << 19;
// The overlays that a fortress or a barricade, an airfield, a radar tower
// and an outpost keep; each excludes the others, and the last three the
// first two.
const KEEPS_WITH_FORT: u32 = 0x1FFF_FFFF;
const KEEPS_WITH_AIRFIELD: u32 = 0x2FFF_FFEF;
const KEEPS_WITH_RADAR: u32 = 0x4FFF_FFEF;
const KEEPS_WITH_OUTPOST: u32 = 0x8FFF_FFEF;
/// The barbarian tribe that a camp gets [guess: the barbarians'].
const CAMP_TRIBE: i16 = 0x4b;
/// The tiles around (x, y) that the tile's set_terrain_at redraws: the tile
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
	fn set_flags(&mut self, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		Tile::base_set_flags(self.0, tile, kind, mask, x, y);
	}
	fn clear_flags(&mut self, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		Tile::base_clear_flags(self.0, tile, kind, mask, x, y);
	}
}

/// A has_ method of the overlays: a bit of get_overlays(player).
fn overlay_bit(t: &Tile, player: u32, bit: u32) -> u8 {
	u8::from(t.get_overlays(player) & bit != 0)
}
fn feature_bit(t: &Tile, bit: u32) -> u8 {
	u8::from(t.get_features() & bit != 0)
}

fn put_flags<C: TileCalls + ?Sized>(c: &mut C, t: TileRef, kind: usize, mask: u32) {
	c.set_flags(t, kind as i32, mask, NOWHERE as i32, NOWHERE as i32);
}
fn drop_flags<C: TileCalls + ?Sized>(c: &mut C, t: TileRef, kind: usize, mask: u32) {
	c.clear_flags(t, kind as i32, mask, NOWHERE as i32, NOWHERE as i32);
}

/// The trade network told of a road's change at (x, y) [guess: it updates
/// the routes there].
fn road_changed(cx: &mut Cx<'_>, x: i32, y: i32) {
	TradeNet::road_changed(cx, x, y);
}

/// The city whose area the tile is in, recomputed, and its method 0x38.
fn recompute_area(gs: &mut GameState, t: TileRef) {
	let Some(city) = find_city(gs, i32::from(gs.tiles[t].city_area)) else {
		return;
	};
	City::recompute_yields_and_happiness(gs, city);
	City::assign_citizens(gs, city, 0);
}

/// The owner of the object with the id in a list of the colonies, airbases,
/// radar towers or outposts, or -1.
fn building_owner_in(
	gs: &GameState,
	list: &crate::id_list::IdList<MapBuildingRef>,
	id: i16,
) -> i32 {
	match list.object(i32::from(id)) {
		Some(b) => i32::from(gs.map_buildings[b].owner()),
		None => -1,
	}
}

/// The TERR record of the terrain (terrain_rule_70 and 74), by the map's
/// record lookup, whose class the original reads before it asks for the
/// terrain. A tile's terrain is one of the scenario's records: the BIQ's
/// and the save's tile readers refuse others, and the setters take the
/// game's own types.
fn terrain_record<'a>(gs: &'a GameState, t: &Tile) -> &'a Terrain {
	let lookup = gs.scenario.map.capture_scenario_record();
	let r#type = t.terrain_type();
	let mut record = None;
	lookup.call(gs, Terrain::TAG, r#type, Some(&mut record));
	crate::state::scenario::terrain(gs, record.expect("the map's record lookup's terrain"))
}

fn or_base(t: &Tile, r#type: i32) -> i32 {
	if r#type == Tile::ANY {
		t.base_terrain()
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
	t: &Tile,
	plain: fn(&Terrain) -> i32,
	landmark: fn(&Terrain) -> i32,
) -> i32 {
	let is_landmark = t.is_landmark() as u8 != 0;
	let rec = crate::state::scenario::terrain(gs, t.terrain_type());
	if is_landmark {
		landmark(rec)
	} else {
		plain(rec)
	}
}

// The base's methods that reach the flag slots, by where those go.

pub(crate) fn set_land_base_in<C: TileCalls + ?Sized>(c: &mut C, t: TileRef, r#type: i32) {
	drop_flags(c, t, Tile::TERRAIN, BASE_BITS);
	let base = if r#type < Tile::FLOOD_PLAIN {
		(r#type as u32) << BASE_SHIFT
	} else {
		(Tile::GRASSLAND as u32) << BASE_SHIFT
	};
	put_flags(c, t, Tile::TERRAIN, base);
}

pub(crate) fn set_water_base_in<C: TileCalls + ?Sized>(c: &mut C, t: TileRef, r#type: i32) {
	drop_flags(c, t, Tile::TERRAIN, BASE_BITS);
	let base = if r#type < Tile::COAST {
		Tile::COAST
	} else if r#type >= Tile::ANY {
		Tile::OCEAN
	} else {
		r#type
	};
	put_flags(c, t, Tile::TERRAIN, (base as u32) << BASE_SHIFT);
}

pub(crate) fn set_terrain_in<C: TileCalls + ?Sized>(c: &mut C, t: TileRef, mut r#type: i32) {
	drop_flags(c, t, Tile::TERRAIN, TYPE_BITS);
	if r#type == Tile::ANY {
		r#type = c.gs().tiles[t].base_terrain();
	}
	put_flags(c, t, Tile::TERRAIN, (r#type as u32) << TYPE_SHIFT);
}

fn remove_river_in<C: TileCalls + ?Sized>(c: &mut C, t: TileRef) {
	c.gs().tiles[t].rivers = 0;
	drop_flags(c, t, Tile::FEATURES, RIVER_FEATURES);
	if c.gs().tiles[t].terrain_type() == Tile::FLOOD_PLAIN {
		set_terrain_in(c, t, Tile::DESERT);
	}
}

/// A desert with a river is a flood plain on a desert. Land types below a
/// flood plain are their own base, a flood plain's is desert, a forest keeps
/// a land base other than desert and the others are on grassland; water is
/// on its own base.
pub(crate) fn base_set_terrain_at_in<C: TileCalls + ?Sized>(
	c: &mut C,
	t: TileRef,
	r#type: i32,
	x: i32,
	y: i32,
) {
	if r#type == Tile::DESERT && c.gs().tiles[t].has_river() != 0 {
		set_terrain_in(c, t, Tile::FLOOD_PLAIN);
		set_land_base_in(c, t, r#type);
	} else {
		set_terrain_in(c, t, r#type);
		if r#type < Tile::FLOOD_PLAIN {
			set_land_base_in(c, t, r#type);
		} else if r#type < Tile::COAST {
			if r#type == Tile::FOREST {
				let base = c.gs().tiles[t].base_terrain();
				if base >= Tile::COAST || base == Tile::DESERT {
					set_land_base_in(c, t, Tile::GRASSLAND);
				}
			} else {
				let base = if r#type == Tile::FLOOD_PLAIN {
					Tile::DESERT
				} else {
					Tile::GRASSLAND
				};
				set_land_base_in(c, t, base);
			}
		} else {
			set_water_base_in(c, t, r#type);
		}
	}
	let gs = c.gs();
	if gs.tile_map.is_some() && (x != -1 || y != -1) {
		gs.scenario.map.base_tile_changed(x, y);
	}
}

/// The old format's terrain types are mapped in the order coast, volcano and
/// marsh, each test of the type it has after the one before.
pub(crate) fn upgrade_in<C: TileCalls + ?Sized>(c: &mut C, t: TileRef, old_format: bool) {
	let version = c.gs().tiles[t].version;
	if version < 5 {
		c.gs().tiles[t].unknown_34 = 0;
	}
	if old_format || version < 4 {
		let old = c.gs().tiles[t].old_flags;
		c.gs().tiles[t].flags[Tile::OVERLAYS] = old & 0xE000_00FF;
		c.gs().tiles[t].flags[Tile::TERRAIN] = old & 0x0000_FF00;
		if old_format {
			c.gs().tiles[t].flags[Tile::FEATURES] = old & 0x5FFF_0000;
			if c.gs().tiles[t].terrain_type() == Tile::COAST {
				set_water_base_in(c, t, Tile::OCEAN);
				set_terrain_in(c, t, Tile::OCEAN);
			}
			if c.gs().tiles[t].terrain_type() == Tile::VOLCANO {
				set_water_base_in(c, t, Tile::SEA);
				set_terrain_in(c, t, Tile::SEA);
			}
			if c.gs().tiles[t].terrain_type() == Tile::MARSH {
				set_water_base_in(c, t, Tile::GRASSLAND);
				set_terrain_in(c, t, Tile::COAST);
			}
		} else {
			c.gs().tiles[t].flags[Tile::FEATURES] = old & 0x5FFF_8000;
		}
	}
	c.gs().tiles[t].version = Tile::CURRENT_VERSION;
}

impl Tile {
	/// Whether the vtable is the tile's, whose slots override the base's.
	fn is_tile(&self) -> bool {
		self.vtable == vtable!(TILE_VTABLE)
	}

	/// The rivers' bits of `mask` cleared, and remove_river once none is left.
	pub fn clear_rivers(cx: &mut Cx<'_>, tile: TileRef, mask: u8) {
		let t = &mut cx.gs.tiles[tile];
		t.rivers &= !mask;
		if t.rivers == 0 {
			Tile::remove_river(cx, tile);
		}
	}

	pub fn set_art(&mut self, v: i32) {
		self.art = v;
	}

	/// Rivers added, and a desert made a flood plain.
	pub fn add_rivers(cx: &mut Cx<'_>, tile: TileRef, mask: u8) {
		let t = &mut cx.gs.tiles[tile];
		t.rivers |= mask;
		if t.terrain_type() == Tile::DESERT {
			Tile::set_terrain(cx, tile, Tile::FLOOD_PLAIN);
		}
	}

	/// Bits 8 to 11 of the terrain.
	pub fn base_terrain(&self) -> i32 {
		(self.terrain_flags() >> BASE_SHIFT & 0xF) as i32
	}

	/// -1, after asking get_building.
	pub fn base_building_owner(&self, gs: &GameState) -> i32 {
		self.get_building();
		-1
	}

	/// -1, after asking get_city.
	pub fn base_city_owner(&self, gs: &GameState) -> i32 {
		self.get_city();
		-1
	}

	/// Clearing a road clears the railroad too. `kind` is one of the three
	/// flags' (Tile::overlays, terrain, features), which every caller passes
	/// as a constant.
	pub fn base_clear_flags(
		gs: &mut GameState,
		tile: TileRef,
		kind: i32,
		mask: u32,
		x: i32,
		y: i32,
	) {
		let f = &mut gs.tiles[tile].flags[kind as usize];
		*f &= !mask;
		if kind == Tile::OVERLAYS as i32 && mask & Tile::ROAD != 0 {
			*f &= !Tile::RAILROAD;
		}
	}

	pub fn get_art(&self) -> i32 {
		self.art
	}

	/// The renderer forwards the whole result to the camp slot
	/// (MapRenderer::draw_buildings).
	pub fn get_barbarian_tribe(&self) -> u32 {
		self.barbarian_tribe as i32 as u32
	}

	pub fn get_building(&self) -> i16 {
		self.building
	}

	/// city_dword forwards the upper bytes with its answer in al (ai_units).
	pub fn get_city(&self) -> u32 {
		self.city as i32 as u32
	}

	pub fn get_features(&self) -> u32 {
		self.flags[Tile::FEATURES]
	}

	pub fn get_landmass(&self) -> i16 {
		self.landmass
	}

	pub fn base_get_overlays(&self, player: u32) -> u32 {
		self.flags[Tile::OVERLAYS]
	}

	pub fn get_rivers(&self) -> u8 {
		self.rivers
	}

	pub fn get_territory(&self) -> u8 {
		self.territory
	}

	pub fn get_unknown_24(&self) -> i32 {
		self.unknown_24
	}

	pub fn get_unknown_34(&self) -> i32 {
		self.unknown_34
	}

	pub fn get_victory_location(&self) -> i16 {
		self.victory_location
	}

	pub fn has_airfield(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::AIRFIELD)
	}

	/// get_building is not -1.
	pub fn has_building(&self) -> u8 {
		u8::from(self.get_building() != -1)
	}

	pub fn has_camp(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::CAMP)
	}

	pub fn has_feature_15(&self) -> u8 {
		feature_bit(self, 1 << 15)
	}

	pub fn has_feature_16(&self) -> u8 {
		feature_bit(self, 1 << 16)
	}

	pub fn has_feature_19(&self) -> u8 {
		feature_bit(self, FEATURE_19_BIT)
	}

	pub fn has_fortress(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::FORTRESS)
	}

	pub fn has_goody_hut(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::GOODY_HUT)
	}

	pub fn has_irrigation(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::IRRIGATION)
	}

	pub fn has_mine(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::MINE)
	}

	pub fn has_pollution_or_craters(&self, player: u32) -> u8 {
		u8::from(self.has_pollution(player) != 0 || self.has_craters(player) != 0)
	}

	pub fn has_radar(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::RADAR)
	}

	pub fn base_has_railroad(&self, gs: &GameState, player: u32) -> u8 {
		overlay_bit(self, player, Tile::RAILROAD)
	}

	pub fn has_river(&self) -> u8 {
		u8::from(self.get_rivers() != 0)
	}

	pub fn has_outpost(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::OUTPOST)
	}

	pub fn has_barricade(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::BARRICADE)
	}

	pub fn has_craters(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::CRATERS)
	}

	pub fn has_pollution(&self, player: u32) -> u8 {
		overlay_bit(self, player, Tile::POLLUTION)
	}

	pub fn base_has_road(&self, gs: &GameState, player: u32) -> u8 {
		overlay_bit(self, player, Tile::ROAD)
	}

	pub fn has_victory_location(&self) -> u8 {
		u8::from(self.get_victory_location() != -1)
	}

	/// Bit 23 of the features: a tile without which its landmass would fall
	/// apart (Map::mark_chokepoints), which the AI asks of city sites and its
	/// ships and units.
	pub fn is_chokepoint(&self) -> u8 {
		feature_bit(self, 1 << 23)
	}

	pub fn is_hills_or_mountains(&self) -> u8 {
		let t = self.terrain_type();
		u8::from(t == Tile::HILLS || t == Tile::MOUNTAINS)
	}

	pub fn is_landmark(&self) -> u32 {
		u32::from(feature_bit(self, LANDMARK_FEATURE))
	}

	pub fn is_pine_forest(&self) -> u8 {
		u8::from(self.terrain_type() == Tile::FOREST && feature_bit(self, PINE_FEATURE) != 0)
	}

	pub fn is_snowcapped(&self) -> u8 {
		u8::from(self.terrain_type() == Tile::MOUNTAINS && feature_bit(self, SNOW_FEATURE) != 0)
	}

	pub fn is_water(&self) -> u8 {
		let t = self.terrain_type();
		u8::from((Tile::COAST..Tile::ANY).contains(&t))
	}

	/// No rivers nor their features, and a flood plain made desert.
	pub fn remove_river(cx: &mut Cx<'_>, tile: TileRef) {
		remove_river_in(cx, tile);
	}

	/// The base's scalar deleting destructor, whose destructor is the
	/// class's own, and with bit 0 the tile freed.
	pub fn base_scalar_deleting_destructor(gs: &mut GameState, tile: TileRef, flags: u32) {
		gs.tiles[tile].vtable = vtable!(TILE_BASE_VTABLE);
		if flags & 1 != 0 {
			gs.tiles.remove(tile);
		}
	}

	pub fn set_barbarian_tribe(&mut self, v: i16) {
		self.barbarian_tribe = v;
	}

	/// A building that is not -1 sets unknown_24 to 0 too.
	pub fn set_building(&mut self, v: i16) {
		if v != -1 {
			self.unknown_24 = 0;
		}
		self.building = v;
	}

	/// A city that is not -1 sets unknown_24 to 0 too.
	pub fn set_city(&mut self, v: i16) {
		if v != -1 {
			self.unknown_24 = 0;
		}
		self.city = v;
	}

	/// Setting an overlay sets or clears those it goes with or excludes.
	/// `kind` is one of the three flags', as base_clear_flags's.
	pub fn base_set_flags(gs: &mut GameState, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		let t = &mut gs.tiles[tile];
		let f = &mut t.flags[kind as usize];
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
			t.unknown_24 = 0;
		}
		if mask & Tile::GOODY_HUT != 0 {
			t.unknown_24 = 0;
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

	pub fn set_landmass(&mut self, v: i16) {
		self.landmass = v;
	}

	pub fn base_set_resource(gs: &mut GameState, tile: TileRef, v: i32) {
		gs.tiles[tile].resource = v;
	}

	/// set_stage stores 0 for any value outside 2..4.
	pub fn set_stage(&mut self, v: i32) {
		self.version = if (2..=4).contains(&v) { v as i8 } else { 0 };
	}

	/// The terrain type, or the base terrain for Tile::any.
	pub fn set_terrain(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		set_terrain_in(cx, tile, r#type);
	}

	/// The terrain and its base, then the map told of (x, y) unless both are
	/// -1.
	pub fn base_set_terrain_at(cx: &mut Cx<'_>, tile: TileRef, r#type: i32, x: i32, y: i32) {
		base_set_terrain_at_in(cx, tile, r#type, x, y);
	}

	pub fn set_territory(&mut self, player: u8) {
		self.territory = player;
	}

	pub fn set_unit(&mut self, v: i32) {
		self.unit = v;
	}

	pub fn set_unknown_24(&mut self, v: i32) {
		self.unknown_24 = v;
	}

	pub fn set_unknown_34(&mut self, v: i32) {
		self.unknown_34 = v;
	}

	pub fn set_victory_location(&mut self, v: i16) {
		self.victory_location = v;
	}

	/// The base terrain: a water type, else coast below it and ocean above.
	pub fn set_water_base(cx: &mut Cx<'_>, tile: TileRef, r#type: i32) {
		set_water_base_in(cx, tile, r#type);
	}

	pub fn terrain_flags(&self) -> u32 {
		self.flags[Tile::TERRAIN]
	}

	/// The terrain that its terrain's worker job (TERR worker_job) makes of it,
	/// the map's of that job [likely]; the base terrain for Tile::any. -1
	/// without a job.
	///
	/// A job past the map's 13, which an edited TERR record gives, is none
	/// as -1 is, where the original reads past the map's jobs.
	pub fn terrain_rule_70(&self, gs: &GameState) -> i32 {
		let job = terrain_record(gs, self).worker_job;
		if job == -1 {
			return -1;
		}
		let Some(job) = gs.scenario.map.jobs.get(job as u32 as usize) else {
			return -1;
		};
		or_base(self, job.changes_terrain)
	}

	/// Its pollution's terrain (TERR pollution_effect), as the record has it.
	pub fn terrain_rule_74(&self, gs: &GameState) -> i32 {
		or_base(self, terrain_record(gs, self).pollution_effect)
	}

	/// Bits 12 to 15 of the terrain.
	pub fn terrain_type(&self) -> i32 {
		(self.terrain_flags() >> TYPE_SHIFT & 0xF) as i32
	}

	/// After reading a record of an older version (a scenario's old format with
	/// `old_format`): flags split from old_flags, the terrain types of the old
	/// format mapped to today's, and the version today's.
	pub fn upgrade(cx: &mut Cx<'_>, tile: TileRef, old_format: bool) {
		upgrade_in(cx, tile, old_format);
	}

	pub fn has_valid_terrain(&self, terrain_count: i32) -> bool {
		let limit = terrain_count.min(Tile::ANY);
		self.terrain_type() < limit && self.base_terrain() < limit
	}

	/// The owner of the building on it, or -1: the list of the building's
	/// kind, by the first of its has_ methods that is true; has_colony asks
	/// them again.
	pub fn building_owner(&self, gs: &GameState) -> i32 {
		if !self.is_tile() {
			return self.base_building_owner(gs);
		}
		if self.has_building() == 0 {
			return -1;
		}
		let id = self.get_building();
		if self.has_airfield(0) != 0 {
			return building_owner_in(gs, &gs.airbase_list, id);
		}
		if self.has_radar(0) != 0 {
			return building_owner_in(gs, &gs.radar_tower_list, id);
		}
		if self.has_outpost(0) != 0 {
			return building_owner_in(gs, &gs.outpost_list, id);
		}
		if self.has_colony() {
			building_owner_in(gs, &gs.colony_list, id)
		} else {
			-1
		}
	}

	/// The owner of the city on it, or -1: get_city twice, and the city
	/// list's lookup inlined.
	pub fn city_owner(&self, gs: &GameState) -> i32 {
		if !self.is_tile() {
			return self.base_city_owner(gs);
		}
		if self.get_city() as i16 == -1 {
			return -1;
		}
		match find_city(gs, i32::from(self.get_city() as i16)) {
			Some(city) => i32::from(gs.cities[city].owner),
			None => -1,
		}
	}

	/// The base's, then for a road of the overlays the trade network told at
	/// (x, y), for the overlays the yields count the city whose area it is in
	/// recomputed, and for pollution, at (x, y) on the map, the cities of the
	/// tiles around recomputed. The offsets of the tiles around (x, y) are
	/// kept in kind's argument slot (dx) and a local (dy).
	pub fn clear_flags(cx: &mut Cx<'_>, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		if !cx.gs.tiles[tile].is_tile() {
			return Tile::base_clear_flags(cx.gs, tile, kind, mask, x, y);
		}
		let road_removed = kind == Tile::OVERLAYS as i32
			&& mask & ROAD_BITS != 0
			&& cx.gs.tiles[tile].get_overlays(0) & Tile::ROAD != 0;
		Tile::base_clear_flags(cx.gs, tile, kind, mask, x, y);
		if road_removed && cx.gs.scenario.map.in_bounds(x, y) {
			road_changed(cx, x, y);
		}
		if mask & YIELD_OVERLAYS != 0 {
			recompute_area(cx.gs, tile);
		}
		if mask & Tile::POLLUTION == 0 || !cx.gs.scenario.map.in_bounds(x, y) {
			return;
		}
		let (mut dx, mut dy) = (kind, 0);
		for n in 1..CITY_AREA_TILES {
			map::neighbor_offset(n, &mut dx, &mut dy);
			let m = &cx.gs.scenario.map;
			let wrap = m.wrap_flags;
			let width = m.width;
			let mut nx = (dx as u32).wrapping_add(x as u32) as i32;
			if wrap & Map::WRAPS_X != 0 {
				if nx < 0 {
					nx += width;
				} else if nx >= width {
					nx -= width;
				}
			}
			let mut ny = (dy as u32).wrapping_add(y as u32) as i32;
			let height = m.height;
			if wrap & Map::WRAPS_Y != 0 {
				if ny < 0 {
					ny += height;
				} else if ny >= height {
					ny -= height;
				}
			}
			if nx < 0 || nx >= width || ny < 0 || ny >= height {
				continue;
			}
			let Some(city) = map::city_at(cx.gs, nx, ny) else {
				continue;
			};
			City::recompute_yields_and_happiness(cx.gs, city);
			City::assign_citizens(cx.gs, city, 0);
		}
	}

	/// What the player knows of the overlays: the base's for player 0 or
	/// one who sees it now, else the low byte the player last saw. The
	/// player's bit is taken modulo 32, as `shl` takes it, and so is the
	/// byte it last saw, which the original reads past the 32 for a player
	/// of 32 or more (a player's id from a save's LEAD record,
	/// `crate::ai::player_ai`'s get_overlays(p->id)).
	pub fn get_overlays(&self, player: u32) -> u32 {
		if !self.is_tile() {
			return self.base_get_overlays(player);
		}
		let p = player as u8;
		let seen = self.visible_by_recon | self.visible[2] | self.visible[1] | self.visible[0];
		if p != 0 && seen & (1u32 << (p & 31)) == 0 {
			return u32::from(self.seen_overlays[(p & 31) as usize]);
		}
		self.base_get_overlays(if p != 0 { player } else { 0 })
	}

	/// None on a city's or a colony's tile whose owner lacks the tech of the
	/// railroad's worker job; otherwise the base's.
	pub fn has_railroad(&self, gs: &GameState, player: u32) -> u8 {
		if !self.is_tile() {
			return self.base_has_railroad(gs, player);
		}
		if !self.owner_has_job_tech(gs, WorkerJob::RAILROAD) {
			return 0;
		}
		self.base_has_railroad(gs, player)
	}

	/// None on a city's or a colony's tile whose owner lacks the tech of the
	/// road's worker job; otherwise the base's.
	pub fn has_road(&self, gs: &GameState, player: u32) -> u8 {
		if !self.is_tile() {
			return self.base_has_road(gs, player);
		}
		if !self.owner_has_job_tech(gs, WorkerJob::ROAD) {
			return 0;
		}
		self.base_has_road(gs, player)
	}

	/// The tile's road and railroad: false where the owner of the city or
	/// colony on it lacks the tech of the worker job.
	fn owner_has_job_tech(&self, gs: &GameState, job: i32) -> bool {
		let mut owner = -1;
		let mut owned = true;
		if self.has_city() {
			owner = self.city_owner(gs);
		} else if self.has_colony() {
			owner = self.building_owner(gs);
		} else {
			owned = false;
		}
		if owned && owner != -1 {
			// A scenario without the job's TFRM record (an edited one of
			// fewer records, or none) asks no tech for it, where the
			// original reads past its records or through null.
			let Some(job) = gs
				.scenario
				.worker_jobs
				.as_ref()
				.and_then(|jobs| jobs.get(job as u32 as usize))
			else {
				return true;
			};
			let tech = job.required_tech;
			if !crate::player::Player::has_tech(gs, owner, tech) {
				return false;
			}
		}
		true
	}

	/// The tile's scalar deleting destructor: its destructor, and with bit 0
	/// the tile freed.
	pub fn scalar_deleting_destructor(cx: &mut Cx<'_>, tile: TileRef, flags: u32) {
		Tile::destroy(cx, tile);
		if flags & 1 != 0 {
			cx.gs.tiles.remove(tile);
		}
	}

	/// A road added for player 0 (kind 0, the road's or the railroad's bit)
	/// tells the trade network at (x, y); a change of the overlays that the
	/// yields count recomputes the city whose area the tile is in, and of
	/// pollution the city there stops working the tile once it is polluted.
	pub fn set_flags(cx: &mut Cx<'_>, tile: TileRef, kind: i32, mask: u32, x: i32, y: i32) {
		if !cx.gs.tiles[tile].is_tile() {
			return Tile::base_set_flags(cx.gs, tile, kind, mask, x, y);
		}
		let road_added = kind == Tile::OVERLAYS as i32
			&& mask & ROAD_BITS != 0
			&& cx.gs.tiles[tile].get_overlays(0) & Tile::ROAD == 0;
		Tile::base_set_flags(cx.gs, tile, kind, mask, x, y);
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
		City::recompute_yields_and_happiness(gs, city);
		let (cx_, cy) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
		let n = gs
			.scenario
			.map
			.neighbor_index(cx_, cy, x, y, CITY_AREA_TILES) as u32;
		City::stop_working_tile(gs, city, n as i32);
		City::assign_citizens(gs, city, 0);
	}

	/// The base's, then the city whose area it is in recomputed.
	pub fn set_resource(gs: &mut GameState, tile: TileRef, v: i32) {
		if !gs.tiles[tile].is_tile() {
			return Tile::base_set_resource(gs, tile, v);
		}
		Tile::base_set_resource(gs, tile, v);
		recompute_area(gs, tile);
	}

	/// The base's, then the city whose area it is in recomputed and the map's
	/// tiles around (x, y) redrawn: those of neighbor_offset, wrapped once
	/// where the map wraps; the original keeps the offsets in its x and y
	/// argument slots, dy in x's and dx in y's, and reads the map's size each
	/// time.
	pub fn set_terrain_at(cx: &mut Cx<'_>, tile: TileRef, r#type: i32, x: i32, y: i32) {
		if !cx.gs.tiles[tile].is_tile() {
			return base_set_terrain_at_in(cx, tile, r#type, x, y);
		}
		let (mut x_slot, mut y_slot) = (x, y);
		base_set_terrain_at_in(cx, tile, r#type, x, y);
		let gs = &mut *cx.gs;
		if let Some(city) = find_city(gs, i32::from(gs.tiles[tile].city_area)) {
			City::recompute_yields_and_happiness(gs, city);
			City::assign_citizens(gs, city, 0);
		}
		let m = &gs.scenario.map;
		if x < 0 || x >= m.width || y < 0 || y >= m.height {
			return;
		}
		let (dx, dy) = (&mut y_slot, &mut x_slot);
		for n in 0..REDRAWN_TILES {
			map::neighbor_offset(n, dx, dy);
			let m = &gs.scenario.map;
			let width = m.width;
			let wrap = m.wrap_flags;
			let mut nx = *dx + x;
			if wrap & Map::WRAPS_X != 0 {
				if nx < 0 {
					nx += width;
				} else if nx >= width {
					nx -= width;
				}
			}
			let mut ny = *dy + y;
			let height = m.height;
			if wrap & Map::WRAPS_Y != 0 {
				if ny < 0 {
					ny += height;
				} else if ny >= height {
					ny -= height;
				}
			}
			if nx >= 0 && nx < width && ny >= 0 && ny < height {
				Map::refresh_tile(gs, nx, ny);
			}
		}
	}

	/// The version where it is 2 to 4 (set_stage's), else 0 [what for: not
	/// known].
	pub fn stage(&self) -> i32 {
		let v = self.version;
		if (2..=4).contains(&v) {
			i32::from(v)
		} else {
			0
		}
	}

	pub fn in_stage(&self) -> bool {
		(2..=4).contains(&self.version)
	}

	/// Whether it has the improvement (unsigned: none above craters), for
	/// player 0: the byte that its has_ method leaves in al, or 0 or 1. The
	/// original inlines has_colony for the colony.
	pub fn has_improvement(&self, gs: &GameState, which: u32) -> u8 {
		let t = self;
		match which as i32 {
			tile::RIVER => u8::from(t.has_river() != 0 || t.get_features() & RIVER_FEATURES != 0),
			tile::GOODY_HUT => t.has_goody_hut(0),
			tile::CAMP => t.has_camp(0),
			tile::FORTRESS => t.has_fortress(0),
			tile::IRRIGATION => t.has_irrigation(0),
			tile::MINE => t.has_mine(0),
			tile::RAILROAD => t.has_railroad(gs, 0),
			tile::ROAD => t.has_road(gs, 0),
			tile::POLLUTION => t.has_pollution(0),
			tile::FEATURE_19 => t.has_feature_19(),
			tile::COLONY => u8::from(
				t.get_building() != -1
					&& t.has_airfield(0) == 0
					&& t.has_radar(0) == 0
					&& t.has_outpost(0) == 0,
			),
			tile::AIRFIELD => t.has_airfield(0),
			tile::RADAR => t.has_radar(0),
			tile::OUTPOST => t.has_outpost(0),
			tile::BARRICADE => t.has_barricade(0),
			tile::VICTORY_LOCATION => t.has_victory_location(),
			tile::UNKNOWN_24 => u8::from(t.get_unknown_24() as u32 != 0),
			tile::CRATERS => t.has_craters(0),
			_ => 0,
		}
	}

	/// An improvement added through the flag methods.
	pub fn add_improvement(cx: &mut Cx<'_>, tile: TileRef, which: u32) {
		let c = cx;
		match which as i32 {
			tile::GOODY_HUT => put_flags(c, tile, Tile::OVERLAYS, Tile::GOODY_HUT),
			tile::CAMP => {
				put_flags(c, tile, Tile::OVERLAYS, Tile::CAMP);
				c.gs.tiles[tile].set_barbarian_tribe(CAMP_TRIBE);
			}
			tile::FORTRESS => put_flags(c, tile, Tile::OVERLAYS, Tile::FORTRESS),
			tile::IRRIGATION => put_flags(c, tile, Tile::OVERLAYS, Tile::IRRIGATION),
			tile::MINE => put_flags(c, tile, Tile::OVERLAYS, Tile::MINE),
			tile::RAILROAD => put_flags(c, tile, Tile::OVERLAYS, Tile::RAILROAD),
			tile::ROAD => put_flags(c, tile, Tile::OVERLAYS, Tile::ROAD),
			tile::POLLUTION => put_flags(c, tile, Tile::OVERLAYS, Tile::POLLUTION),
			tile::FEATURE_19 => put_flags(c, tile, Tile::FEATURES, FEATURE_19_BIT),
			tile::BARRICADE => put_flags(c, tile, Tile::OVERLAYS, Tile::BARRICADE),
			tile::UNKNOWN_24 => c.gs.tiles[tile].set_unknown_24(1),
			tile::CRATERS => put_flags(c, tile, Tile::OVERLAYS, Tile::CRATERS),
			_ => {}
		}
	}

	/// An improvement removed through the flag methods.
	pub fn remove_improvement(cx: &mut Cx<'_>, tile: TileRef, which: u32) {
		let c = cx;
		match which as i32 {
			tile::RIVER => Tile::remove_river(c, tile),
			tile::GOODY_HUT => drop_flags(c, tile, Tile::OVERLAYS, Tile::GOODY_HUT),
			tile::CAMP => {
				drop_flags(c, tile, Tile::OVERLAYS, Tile::CAMP);
				c.gs.tiles[tile].set_barbarian_tribe(-1);
			}
			tile::FORTRESS => drop_flags(c, tile, Tile::OVERLAYS, Tile::FORTRESS),
			tile::IRRIGATION => drop_flags(c, tile, Tile::OVERLAYS, Tile::IRRIGATION),
			tile::MINE => drop_flags(c, tile, Tile::OVERLAYS, Tile::MINE),
			tile::RAILROAD => drop_flags(c, tile, Tile::OVERLAYS, Tile::RAILROAD),
			tile::ROAD => drop_flags(c, tile, Tile::OVERLAYS, Tile::ROAD),
			tile::POLLUTION => drop_flags(c, tile, Tile::OVERLAYS, Tile::POLLUTION),
			tile::FEATURE_19 => drop_flags(c, tile, Tile::FEATURES, FEATURE_19_BIT),
			tile::COLONY => c.gs.tiles[tile].set_building(-1),
			tile::AIRFIELD => {
				c.gs.tiles[tile].set_building(-1);
				drop_flags(c, tile, Tile::OVERLAYS, Tile::AIRFIELD);
			}
			tile::RADAR => {
				c.gs.tiles[tile].set_building(-1);
				drop_flags(c, tile, Tile::OVERLAYS, Tile::RADAR);
			}
			tile::OUTPOST => {
				c.gs.tiles[tile].set_building(-1);
				drop_flags(c, tile, Tile::OVERLAYS, Tile::OUTPOST);
			}
			tile::BARRICADE => drop_flags(c, tile, Tile::OVERLAYS, Tile::BARRICADE),
			tile::VICTORY_LOCATION => c.gs.tiles[tile].set_victory_location(-1),
			tile::UNKNOWN_24 => c.gs.tiles[tile].set_unknown_24(0),
			tile::CRATERS => drop_flags(c, tile, Tile::OVERLAYS, Tile::CRATERS),
			_ => {}
		}
	}

	/// get_city is not -1.
	pub fn has_city(&self) -> bool {
		self.get_city() as i16 != -1
	}

	/// get_unit is not -1.
	pub fn has_units(&self) -> bool {
		self.get_unit() != -1
	}

	/// A building that is not an airfield, a radar tower or an outpost.
	pub fn has_colony(&self) -> bool {
		self.get_building() != -1
			&& self.has_airfield(0) == 0
			&& self.has_radar(0) == 0
			&& self.has_outpost(0) == 0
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

	/// Whether its city is the one the player's unknown_1608 holds for its
	/// landmass. The original indexes the players' unknown_1608 from the first
	/// player's, unchecked, and asks for the landmass before the city.
	///
	/// A player past the 32 (a unit's owner from an edited save) or a
	/// landmass past the player's array (a tile's from an edited save, or a
	/// player without the array) holds no city, where the original reads
	/// past the players or the array.
	pub fn is_landmass_city(&self, gs: &GameState, player: i32) -> bool {
		if !self.has_city() {
			return false;
		}
		let land = i32::from(self.get_landmass());
		let Some(held) = gs
			.players
			.get(player as u32 as usize)
			.and_then(|p| p.unknown_1608.as_ref())
			.and_then(|cities| cities.get(land as u32 as usize))
		else {
			return false;
		};
		i32::from(self.get_city() as i16) == *held
	}

	/// Whether it has a road that the player may use: one outside the territory
	/// of a player at war with them. The original indexes the players' at_war
	/// from the first player's.
	pub fn has_road_for(&self, gs: &GameState, player: u8) -> bool {
		if self.has_road(gs, 0) == 0 {
			return false;
		}
		if player == 0 {
			return true;
		}
		if self.get_territory() == 0 {
			return true;
		}
		let owner = self.get_territory();
		// The player is one the path search and the trade network index the
		// players with before they ask. A territory past the 32 players, an
		// edited save's tile's, is of no player at war, where the original
		// reads past at_war into the player's next fields.
		if u32::from(owner) >= crate::player::Player::COUNT {
			return true;
		}
		!gs.players[player as usize].is_at_war_with(u32::from(owner))
	}

	/// The scalar deleting destructor of the tile whose record it is (the
	/// record's vtable's slot 0): the tile's or its base's, by its vtable.
	pub fn io_delete_this(cx: &mut Cx<'_>, tile: TileRef, flags: u32) {
		if cx.gs.tiles[tile].is_tile() {
			Tile::scalar_deleting_destructor(cx, tile, flags);
		} else {
			Tile::base_scalar_deleting_destructor(cx.gs, tile, flags);
		}
	}
}
