//! The map's and the landmasses' list's ends, and the map buildings'
//! constructors.

use civ3_base::layout::SavedRange;
use civ3_base::{record_code, string, vtable};

use crate::id_list::LandmassList;
use crate::list_classes::{
	airfield_item_vtable, colony_item_vtable, list_item_vtable, outpost_item_vtable,
	radar_tower_item_vtable, victory_location_item_vtable,
};
use crate::map::{Continent, Map};
use crate::object_lifetimes::{construct_dataio, destruct_dataio, place_of, set_block_at};
use crate::source_literals::str_vloc;
use crate::state::{Cx, GameState};
use crate::tile::{MapBuilding, MapBuildingRef, airbase_block, map_building_block};

string!(str_aibs = b"aibs");
string!(str_clny = b"Clny");
string!(str_outp = b"outp");
string!(str_radt = b"radt");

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
	b.item_vtable = list_item_vtable;
	b.io.fourcc = record_code(fourcc, true);
	set_block_at(&mut b.io, place_of(building), block);
}

fn colony_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(str_clny.get()), &map_building_block, building);
	b.io.vtable = vtable!(colony_vtable);
	b.item_vtable = colony_item_vtable;
}

fn airfield_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(str_aibs.get()), &airbase_block, building);
	b.io.vtable = vtable!(airfield_vtable);
	b.item_vtable = airfield_item_vtable;
	b.airlifted = 0;
}

fn outpost_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(str_outp.get()), &map_building_block, building);
	b.io.vtable = vtable!(outpost_vtable);
	b.item_vtable = outpost_item_vtable;
}

fn radar_tower_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(str_radt.get()), &map_building_block, building);
	b.io.vtable = vtable!(radar_tower_vtable);
	b.item_vtable = radar_tower_item_vtable;
}

fn victory_location_on(b: &mut MapBuilding, building: MapBuildingRef) {
	construct_on(b, text4(str_vloc.get()), &map_building_block, building);
	b.io.vtable = vtable!(victory_location_vtable);
	b.item_vtable = victory_location_item_vtable;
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
		m.vtable = vtable!(map_base_vtable);
		m.resource_counts = None;
		Map::free_tiles(cx);
	}

	/// Its resource counts, tiles and landmasses freed.
	pub fn free_all(cx: &mut Cx<'_>) {
		cx.gs.scenario.map.resource_counts = None;
		Map::free_tiles(cx);
		if cx.gs.scenario.map.vtable == vtable!(map_vtable) {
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
