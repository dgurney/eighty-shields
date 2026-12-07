//! The map's and the landmasses' list's ends, and the map buildings'
//! constructors.

use civ3_base::layout::SavedRange;
use civ3_base::{record_code, vtable};

use crate::id_list::LandmassList;
use crate::list_classes::{
	AIRFIELD_ITEM_VTABLE, COLONY_ITEM_VTABLE, LIST_ITEM_VTABLE, OUTPOST_ITEM_VTABLE,
	RADAR_TOWER_ITEM_VTABLE, VICTORY_LOCATION_ITEM_VTABLE,
};
use crate::map::{Continent, Map};
use crate::object_lifetimes::{construct_dataio, destruct_dataio, place_of, set_block_at};
use crate::source_literals::STR_VLOC;
use crate::state::{Cx, GameState};
use crate::tile::{AIRBASE_BLOCK, MAP_BUILDING_BLOCK, MapBuilding, MapBuildingRef};

const STR_AIBS: &[u8] = b"aibs";
const STR_CLNY: &[u8] = b"Clny";
const STR_OUTP: &[u8] = b"outp";
const STR_RADT: &[u8] = b"radt";

impl LandmassList {
	/// The map's landmasses' list ended, each landmass deleted (its slot 0
	/// with 1).
	pub fn destruct(cx: &mut Cx<'_>) {
		let landmasses = cx.gs.scenario.map.landmasses.delete_items();
		for landmass in landmasses {
			Continent::delete_with(cx.gs, landmass, 1);
		}
	}

	/// The list ended; it is freed with the map that holds it.
	pub fn delete_with(cx: &mut Cx<'_>, flags: u32) {
		LandmassList::destruct(cx);
	}
}

/// A building's constructors in place: its DataIO and list-item bases, then
/// its class's FOURCC and block, then its class's vtables and fields.
fn construct_on(
	b: &mut MapBuilding,
	fourcc: &[u8; 4],
	block: &SavedRange,
	building: MapBuildingRef,
) {
	construct_dataio(&mut b.io);
	b.item_vtable = LIST_ITEM_VTABLE;
	b.io.fourcc = record_code(fourcc, true);
	set_block_at(&mut b.io, place_of(building), block);
}

fn colony_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(STR_CLNY), &MAP_BUILDING_BLOCK, building);
	b.io.vtable = vtable!(COLONY_VTABLE);
	b.item_vtable = COLONY_ITEM_VTABLE;
}

fn airfield_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(STR_AIBS), &AIRBASE_BLOCK, building);
	b.io.vtable = vtable!(AIRFIELD_VTABLE);
	b.item_vtable = AIRFIELD_ITEM_VTABLE;
	b.airlifted = 0;
}

fn outpost_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(STR_OUTP), &MAP_BUILDING_BLOCK, building);
	b.io.vtable = vtable!(OUTPOST_VTABLE);
	b.item_vtable = OUTPOST_ITEM_VTABLE;
}

fn radar_tower_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(STR_RADT), &MAP_BUILDING_BLOCK, building);
	b.io.vtable = vtable!(RADAR_TOWER_VTABLE);
	b.item_vtable = RADAR_TOWER_ITEM_VTABLE;
}

fn victory_location_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(STR_VLOC), &MAP_BUILDING_BLOCK, building);
	b.io.vtable = vtable!(VICTORY_LOCATION_VTABLE);
	b.item_vtable = VICTORY_LOCATION_ITEM_VTABLE;
	b.owner_word = -1;
}

impl MapBuilding {
	/// A building's record of `fourcc` and `block`, and its list item: the
	/// building `building` will be, from a new object.
	pub fn new(fourcc: &[u8; 4], block: &SavedRange, building: MapBuildingRef) -> Self {
		let mut b = MapBuilding::default();
		construct_on(&mut b, fourcc, block, building);
		b
	}

	// 0x005da860..0x005dbce0
	pub fn new_colony(building: MapBuildingRef) -> Self {
		let mut b = MapBuilding::default();
		colony_on(&mut b, building);
		b
	}

	pub fn new_airfield(building: MapBuildingRef) -> Self {
		let mut b = MapBuilding::default();
		airfield_on(&mut b, building);
		b
	}

	pub fn new_outpost(building: MapBuildingRef) -> Self {
		let mut b = MapBuilding::default();
		outpost_on(&mut b, building);
		b
	}

	pub fn new_radar_tower(building: MapBuildingRef) -> Self {
		let mut b = MapBuilding::default();
		radar_tower_on(&mut b, building);
		b
	}

	pub fn new_victory_location(building: MapBuildingRef) -> Self {
		let mut b = MapBuilding::default();
		victory_location_on(&mut b, building);
		b
	}
}

/// A FOURCC's text of four letters.
fn text4(text: &[u8]) -> &[u8; 4] {
	text.try_into().expect("a FOURCC's four letters")
}

impl Map {
	/// The base's destructor: from here the map is its base, whose methods its
	/// calls reach: its resource counts and its tiles freed.
	pub fn destroy_base(cx: &mut Cx<'_>) {
		let m = &mut cx.gs.scenario.map;
		m.vtable = vtable!(MAP_BASE_VTABLE);
		m.resource_counts = None;
		Map::free_tiles(cx);
	}

	/// Its resource counts, tiles and landmasses freed.
	pub fn free_all(cx: &mut Cx<'_>) {
		cx.gs.scenario.map.resource_counts = None;
		Map::free_tiles(cx);
		if cx.gs.scenario.map.vtable == vtable!(MAP_VTABLE) {
			Map::clear_continents(cx.gs);
		} else {
			Map::base_clear_continents(cx.gs);
		}
	}

	/// The map's destructor and, with bit 0, its free; the map is the
	/// scenario's, freed with it. The map's own (0x005dc3cf) has nothing of
	/// its own: its renderer's end (its resource sprites freed, then its
	/// sprites and surface), its landmasses' list's, and its DataIO's come as
	/// its members' and bases'.
	pub fn scalar_deleting_destructor(cx: &mut Cx<'_>, flags: u32) {
		cx.ui.map_renderer_end(cx.gs, cx.es);
		LandmassList::destruct(cx);
		destruct_dataio(&mut cx.gs.scenario.map.world_record);
		Map::destroy_base(cx);
	}

	/// The scalar deleting destructor of the map whose WRLD record it is (the
	/// record's vtable's slot 0).
	pub fn world_delete_this(cx: &mut Cx<'_>, flags: u32) {
		Map::scalar_deleting_destructor(cx, flags);
	}
}

/// A colony's record and list item ("CLNY") made in its place.
pub fn colony_construct(gs: &mut GameState, building: MapBuildingRef) {
	colony_on(&mut gs.map_buildings[building], building);
}

pub fn airfield_construct(gs: &mut GameState, building: MapBuildingRef) {
	airfield_on(&mut gs.map_buildings[building], building);
}

pub fn outpost_construct(gs: &mut GameState, building: MapBuildingRef) {
	outpost_on(&mut gs.map_buildings[building], building);
}

pub fn radar_tower_construct(gs: &mut GameState, building: MapBuildingRef) {
	radar_tower_on(&mut gs.map_buildings[building], building);
}

/// Its holder's dword -1, among the rest.
pub fn victory_location_construct(gs: &mut GameState, building: MapBuildingRef) {
	victory_location_on(&mut gs.map_buildings[building], building);
}
