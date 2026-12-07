//! The game's lists' and their items' classes, each class's identity (its
//! original vtable, which its constructors write to its `vtable` or
//! `item_vtable` field), and the methods called through those vtables,
//! each the function its vtable's slot holds; and the storage of the
//! nodes of the lists that own them.

use civ3_base::diagnostics::{vtable_dropped_trap, vtable_purecall_trap};
use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::{Layout, OriginalLayout, SaveBytes, Shape, not_saved};
use civ3_base::{Arena, Vtable, vtable};

use crate::city::CityRef;
use crate::engine::dataio::DataIO;
use crate::map::{Continent, ContinentRef};
use crate::player::PlayerHash;
use crate::state::{Cx, GameState};
use crate::tile::{MapBuilding, MapBuildingRef};

// The items' identities.
/// 0x00669058
pub const LIST_ITEM_VTABLE: Vtable = vtable!(LIST_ITEM_VTABLE);
/// 0x00668fa0
pub const CITY_BASE_ITEM_VTABLE: Vtable = vtable!(CITY_BASE_ITEM_VTABLE);
/// 0x0066dc70
pub const CITY_ITEM_VTABLE: Vtable = vtable!(CITY_ITEM_VTABLE);
/// 0x0066fad8
pub const UNIT_BASE_ITEM_VTABLE: Vtable = vtable!(UNIT_BASE_ITEM_VTABLE);
/// 0x0066dce8
pub const UNIT_ITEM_VTABLE: Vtable = vtable!(UNIT_ITEM_VTABLE);
/// 0x00669070
pub const CITIZEN_ITEM_VTABLE: Vtable = vtable!(CITIZEN_ITEM_VTABLE);
/// 0x00670508
pub const CONTINENT_ITEM_VTABLE: Vtable = vtable!(CONTINENT_ITEM_VTABLE);
/// 0x00670314
pub const COLONY_ITEM_VTABLE: Vtable = vtable!(COLONY_ITEM_VTABLE);
/// 0x0067032c
pub const AIRFIELD_ITEM_VTABLE: Vtable = vtable!(AIRFIELD_ITEM_VTABLE);
/// 0x00670344
pub const OUTPOST_ITEM_VTABLE: Vtable = vtable!(OUTPOST_ITEM_VTABLE);
/// 0x0067035c
pub const RADAR_TOWER_ITEM_VTABLE: Vtable = vtable!(RADAR_TOWER_ITEM_VTABLE);
/// 0x006702fc
pub const VICTORY_LOCATION_ITEM_VTABLE: Vtable = vtable!(VICTORY_LOCATION_ITEM_VTABLE);

// The lists' identities.
/// 0x00669040
pub const CITIZENS_LIST_VTABLE: Vtable = vtable!(CITIZENS_LIST_VTABLE);
/// 0x0066a668
pub const LANDMASS_LIST_VTABLE: Vtable = vtable!(LANDMASS_LIST_VTABLE);
/// 0x0066cad0
pub const CITY_ID_LIST_VTABLE: Vtable = vtable!(CITY_ID_LIST_VTABLE);
/// 0x0066cad4
pub const COLONY_ID_LIST_VTABLE: Vtable = vtable!(COLONY_ID_LIST_VTABLE);
/// 0x0066cad8
pub const AIRBASE_ID_LIST_VTABLE: Vtable = vtable!(AIRBASE_ID_LIST_VTABLE);
/// 0x0066cadc
pub const RADAR_TOWER_ID_LIST_VTABLE: Vtable = vtable!(RADAR_TOWER_ID_LIST_VTABLE);
/// 0x0066cae0
pub const OUTPOST_ID_LIST_VTABLE: Vtable = vtable!(OUTPOST_ID_LIST_VTABLE);
/// 0x0066cae4
pub const VICTORY_LOCATION_ID_LIST_VTABLE: Vtable = vtable!(VICTORY_LOCATION_ID_LIST_VTABLE);
/// 0x0066cae8
pub const UNIT_ID_LIST_VTABLE: Vtable = vtable!(UNIT_ID_LIST_VTABLE);
/// 0x0066f8e0
pub const DEFERRED_DELETIONS_VTABLE: Vtable = vtable!(DEFERRED_DELETIONS_VTABLE);
/// 0x00666ac4
pub const TRIPLE_NODE_VTABLE: Vtable = vtable!(TRIPLE_NODE_VTABLE);
/// 0x00666ac0
pub const TRIPLE_LIST_VTABLE: Vtable = vtable!(TRIPLE_LIST_VTABLE);
/// 0x00666b34
pub const UNIT_ID_NODE_VTABLE: Vtable = vtable!(UNIT_ID_NODE_VTABLE);
/// 0x00666b2c
pub const UNIT_IDS_VTABLE: Vtable = vtable!(UNIT_IDS_VTABLE);
/// 0x00666b30
pub const RING_VTABLE: Vtable = vtable!(RING_VTABLE);
/// 0x0066d4fc
pub const HISTORY_TURN_VTABLE: Vtable = vtable!(HISTORY_TURN_VTABLE);
/// 0x0066caec
pub const TILE_UNITS_VTABLE: Vtable = vtable!(TILE_UNITS_VTABLE);
/// 0x0066cc14
pub const PLAYER_HASH_BASE_VTABLE: Vtable = vtable!(PLAYER_HASH_BASE_VTABLE);
/// 0x0066dc1c
pub const PLAYER_HASH_VTABLE: Vtable = vtable!(PLAYER_HASH_VTABLE);

/// CityBase's slot 0 (`city_base_item_vtable`), which is never called on a
/// live city because the base vtable is only installed during construction.
pub fn city_base_delete_with(city: CityRef, flags: u32) -> ! {
	vtable_dropped_trap("city_base_item_vtable", 0x0, "city_base_item_delete")
}

/// player_hash_base_vtable's pure slots: allocate (0x4), grow (0x8), too
/// full (0x10) and a key's bucket (0x18).
pub fn player_hash_base_allocate_buckets() -> ! {
	vtable_purecall_trap("player_hash_base_vtable", 0x4, "_purecall")
}
pub fn player_hash_base_grow_buckets() -> ! {
	vtable_purecall_trap("player_hash_base_vtable", 0x8, "_purecall")
}
pub fn player_hash_base_is_too_full() -> ! {
	vtable_purecall_trap("player_hash_base_vtable", 0x10, "_purecall")
}
pub fn player_hash_base_bucket_for(key: i32) -> ! {
	vtable_purecall_trap("player_hash_base_vtable", 0x18, "_purecall")
}

impl PlayerHash {
	/// The slot gives a dword whose low byte is the answer.
	pub fn is_too_full(&mut self) -> bool {
		self.too_full() as u8 != 0
	}
}

/// The nodes of a list that owns them (a TripleList's, a UnitIdList's, the
/// history's turns, the network queue's): the original's heap blocks that
/// only their list points to, kept with the list. It is not one of the
/// original's fields: it takes no bytes of the list's layout, the value
/// hash walks the nodes through the list's own links, and no record holds
/// it.
#[derive(Clone, Debug)]
pub struct NodeStore<T>(pub Arena<T>);

impl<T> Default for NodeStore<T> {
	fn default() -> Self {
		Self(Arena::new())
	}
}
impl<T> std::ops::Deref for NodeStore<T> {
	type Target = Arena<T>;
	fn deref(&self) -> &Arena<T> {
		&self.0
	}
}
impl<T> std::ops::DerefMut for NodeStore<T> {
	fn deref_mut(&mut self) -> &mut Arena<T> {
		&mut self.0
	}
}
impl<T> OriginalLayout for NodeStore<T> {
	const LAYOUT: Layout = Layout {
		name: "nodes",
		size: 0,
		align: 1,
		shape: Shape::Bytes,
	};
}
impl<T> Visit for NodeStore<T> {
	fn visit(&self, _: &mut Hasher<'_>) {}
}
impl<T> SaveBytes for NodeStore<T> {
	fn save_bytes(&self, _: u32, _: u32, _: &mut [u8]) {
		not_saved()
	}
	fn load_bytes(&mut self, _: u32, _: u32, _: &[u8]) {
		not_saved()
	}
}

impl Continent {
	/// The list item's slot 0 (continent_item_vtable): the landmass's
	/// vector deleting destructor.
	pub fn delete_with(gs: &mut GameState, continent: ContinentRef, flags: u32) {
		Continent::vector_delete(gs, continent, flags);
	}
}

// The list item's slot 0 of each kind of building: its record's slot 0,
// the class's scalar deleting destructor, which takes the context as every
// record's slot does.
impl MapBuilding {
	/// The slot as a list calls it: the function of the building's item
	/// vtable.
	pub fn delete_with(cx: &mut Cx<'_>, building: MapBuildingRef, flags: u32) {
		match cx.gs.map_buildings[building].item_vtable {
			v if v == COLONY_ITEM_VTABLE => MapBuilding::colony_delete_with(cx, building, flags),
			v if v == AIRFIELD_ITEM_VTABLE => {
				MapBuilding::airfield_delete_with(cx, building, flags)
			}
			v if v == OUTPOST_ITEM_VTABLE => MapBuilding::outpost_delete_with(cx, building, flags),
			v if v == RADAR_TOWER_ITEM_VTABLE => {
				MapBuilding::radar_tower_delete_with(cx, building, flags)
			}
			_ => MapBuilding::victory_location_delete_with(cx, building, flags),
		}
	}

	pub fn colony_delete_with(cx: &mut Cx<'_>, mut building: MapBuildingRef, flags: u32) {
		building.delete_this(cx, flags);
	}

	pub fn airfield_delete_with(cx: &mut Cx<'_>, mut building: MapBuildingRef, flags: u32) {
		building.delete_this(cx, flags);
	}

	pub fn outpost_delete_with(cx: &mut Cx<'_>, mut building: MapBuildingRef, flags: u32) {
		building.delete_this(cx, flags);
	}

	pub fn radar_tower_delete_with(cx: &mut Cx<'_>, mut building: MapBuildingRef, flags: u32) {
		building.delete_this(cx, flags);
	}

	pub fn victory_location_delete_with(cx: &mut Cx<'_>, mut building: MapBuildingRef, flags: u32) {
		building.delete_this(cx, flags);
	}
}
