// The game's lists' and their items' classes: each class's identity, its
// original vtable, and the methods called through it, each the function its
// vtable's slot holds.
#include "civ3/game/city.h"
#include "civ3/game/continents.h"
#include "civ3/game/game_statics.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_life.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/game/player.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/unit_id_list.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// list_item_vtable, 0x00669058
civ3::Vtable civ3::IdItem::item_class() const { return CIV3_VTABLE(list_item_vtable); }
void civ3::IdItem::delete_with(uint32_t flags) { civ3::game::list_item_delete(this, flags); }

// city_base_item_vtable, 0x00668fa0
civ3::Vtable civ3::CityBase::item_class() const { return CIV3_VTABLE(city_base_item_vtable); }
void civ3::CityBase::delete_with(uint32_t) { civ3::detail::vtable_dropped_trap("city_base_item_vtable", 0x0, "city_base_item_delete"); }

// city_item_vtable, 0x0066dc70
civ3::Vtable civ3::City::item_class() const { return CIV3_VTABLE(city_item_vtable); }
void civ3::City::delete_with(uint32_t flags) { civ3::game::city_item_delete(this, flags); }

// unit_base_item_vtable, 0x0066fad8
civ3::Vtable civ3::UnitBase::item_class() const { return CIV3_VTABLE(unit_base_item_vtable); }
void civ3::UnitBase::delete_with(uint32_t flags) { civ3::units::base_delete_from_item(this, static_cast<int32_t>(flags)); }

// unit_item_vtable, 0x0066dce8
civ3::Vtable civ3::Unit::item_class() const { return CIV3_VTABLE(unit_item_vtable); }
void civ3::Unit::delete_with(uint32_t flags) { civ3::game::unit_item_delete(this, static_cast<int32_t>(flags)); }

// citizen_item_vtable, 0x00669070
civ3::Vtable civ3::Citizen::item_class() const { return CIV3_VTABLE(citizen_item_vtable); }
void civ3::Citizen::delete_with(uint32_t flags) { civ3::game::citizen_item_delete(this, flags); }

// continent_item_vtable, 0x00670508
civ3::Vtable civ3::Continent::item_class() const { return CIV3_VTABLE(continent_item_vtable); }
void civ3::Continent::delete_with(uint32_t flags) { civ3::map_object::continent_item_delete(this, flags); }

// colony_item_vtable, 0x00670314
civ3::Vtable civ3::Colony::item_class() const { return CIV3_VTABLE(colony_item_vtable); }
void civ3::Colony::delete_with(uint32_t flags) { civ3::map_object::item_delete(this, flags); }

// airfield_item_vtable, 0x0067032c
civ3::Vtable civ3::Airfield::item_class() const { return CIV3_VTABLE(airfield_item_vtable); }
void civ3::Airfield::delete_with(uint32_t flags) { civ3::map_object::item_delete(this, flags); }

// outpost_item_vtable, 0x00670344
civ3::Vtable civ3::Outpost::item_class() const { return CIV3_VTABLE(outpost_item_vtable); }
void civ3::Outpost::delete_with(uint32_t flags) { civ3::map_object::item_delete(this, flags); }

// radar_tower_item_vtable, 0x0067035c
civ3::Vtable civ3::RadarTower::item_class() const { return CIV3_VTABLE(radar_tower_item_vtable); }
void civ3::RadarTower::delete_with(uint32_t flags) { civ3::map_object::item_delete(this, flags); }

// victory_location_item_vtable, 0x006702fc
civ3::Vtable civ3::VictoryLocation::item_class() const { return CIV3_VTABLE(victory_location_item_vtable); }
void civ3::VictoryLocation::delete_with(uint32_t flags) { civ3::map_object::item_delete(this, flags); }

// citizens_list_vtable, 0x00669040
civ3::Vtable civ3::CitizensList::list_class() const { return CIV3_VTABLE(citizens_list_vtable); }
void civ3::CitizensList::delete_with(uint32_t flags) { civ3::game::citizens_list_delete(this, flags); }

// landmass_list_vtable, 0x0066a668
civ3::Vtable civ3::LandmassList::list_class() const { return CIV3_VTABLE(landmass_list_vtable); }
void civ3::LandmassList::delete_with(uint32_t flags) { civ3::landmass_list::delete_with(this, flags); }

// city_id_list_vtable, 0x0066cad0
civ3::Vtable civ3::CityIdList::list_class() const { return CIV3_VTABLE(city_id_list_vtable); }
void civ3::CityIdList::delete_with(uint32_t flags) { civ3::game::city_id_list_delete(this, flags); }

// colony_id_list_vtable, 0x0066cad4
civ3::Vtable civ3::ColonyIdList::list_class() const { return CIV3_VTABLE(colony_id_list_vtable); }
void civ3::ColonyIdList::delete_with(uint32_t flags) { civ3::game::colony_list_delete(this, flags); }

// airbase_id_list_vtable, 0x0066cad8
civ3::Vtable civ3::AirbaseIdList::list_class() const { return CIV3_VTABLE(airbase_id_list_vtable); }
void civ3::AirbaseIdList::delete_with(uint32_t flags) { civ3::game::airbase_list_delete(this, flags); }

// radar_tower_id_list_vtable, 0x0066cadc
civ3::Vtable civ3::RadarTowerIdList::list_class() const { return CIV3_VTABLE(radar_tower_id_list_vtable); }
void civ3::RadarTowerIdList::delete_with(uint32_t flags) { civ3::game::radar_tower_list_delete(this, flags); }

// outpost_id_list_vtable, 0x0066cae0
civ3::Vtable civ3::OutpostIdList::list_class() const { return CIV3_VTABLE(outpost_id_list_vtable); }
void civ3::OutpostIdList::delete_with(uint32_t flags) { civ3::game::outpost_list_delete(this, flags); }

// victory_location_id_list_vtable, 0x0066cae4
civ3::Vtable civ3::VictoryLocationIdList::list_class() const { return CIV3_VTABLE(victory_location_id_list_vtable); }
void civ3::VictoryLocationIdList::delete_with(uint32_t flags) { civ3::game::victory_location_list_delete(this, flags); }

// unit_id_list_vtable, 0x0066cae8
civ3::Vtable civ3::UnitList::list_class() const { return CIV3_VTABLE(unit_id_list_vtable); }
void civ3::UnitList::delete_with(uint32_t flags) { civ3::game::unit_list_delete(this, flags); }

// deferred_deletions_vtable, 0x0066f8e0
civ3::Vtable civ3::DeferredDeletions::list_class() const { return CIV3_VTABLE(deferred_deletions_vtable); }
void civ3::DeferredDeletions::delete_with(uint32_t flags) { civ3::game::deferred_deletions_delete(this, flags); }

// triple_node_vtable, 0x00666ac4
civ3::Vtable civ3::TripleNode::class_vtable() const { return CIV3_VTABLE(triple_node_vtable); }
void civ3::TripleNode::delete_with(uint32_t flags) { civ3::game::triple_node_delete(this, flags); }

// triple_list_vtable, 0x00666ac0
civ3::Vtable civ3::TripleList::class_vtable() const { return CIV3_VTABLE(triple_list_vtable); }

// unit_id_node_vtable, 0x00666b34
civ3::Vtable civ3::UnitIdNode::class_vtable() const { return CIV3_VTABLE(unit_id_node_vtable); }
civ3::UnitIdNode* civ3::UnitIdNode::delete_with(uint32_t flags) { return civ3::game::unit_id_node_delete(this, flags); }

// unit_ids_vtable, 0x00666b2c
civ3::Vtable civ3::UnitIdList::class_vtable() const { return CIV3_VTABLE(unit_ids_vtable); }

// ring_vtable, 0x00666b30
civ3::Vtable civ3::Ring::class_vtable() const { return CIV3_VTABLE(ring_vtable); }

// history_turn_vtable, 0x0066d4fc
civ3::Vtable civ3::HistoryTurn::class_vtable() const { return CIV3_VTABLE(history_turn_vtable); }
void civ3::HistoryTurn::delete_with(uint32_t flags) { civ3::game::history_turn_delete(this, flags); }

// tile_units_vtable, 0x0066caec
civ3::Vtable civ3::TileUnits::class_vtable() const { return CIV3_VTABLE(tile_units_vtable); }

// player_hash_base_vtable, 0x0066cc14
civ3::Vtable civ3::PlayerHashBase::class_vtable() const { return CIV3_VTABLE(player_hash_base_vtable); }
void civ3::PlayerHashBase::allocate_buckets() { civ3::detail::vtable_purecall_trap("player_hash_base_vtable", 0x4, "_purecall"); }
void civ3::PlayerHashBase::grow_buckets() { civ3::detail::vtable_purecall_trap("player_hash_base_vtable", 0x8, "_purecall"); }
bool civ3::PlayerHashBase::is_too_full() { civ3::detail::vtable_purecall_trap("player_hash_base_vtable", 0x10, "_purecall"); }
uint32_t civ3::PlayerHashBase::bucket_for(int32_t) { civ3::detail::vtable_purecall_trap("player_hash_base_vtable", 0x18, "_purecall"); }

// player_hash_vtable, 0x0066dc1c
civ3::Vtable civ3::PlayerHash::class_vtable() const { return CIV3_VTABLE(player_hash_vtable); }
void civ3::PlayerHash::allocate_buckets() { civ3::player_hash::allocate(this); }
void civ3::PlayerHash::grow_buckets() { civ3::player_hash::grow(this); }
// The slot gives a dword whose low byte is the answer.
bool civ3::PlayerHash::is_too_full() { return static_cast<uint8_t>(civ3::game::player_hash_too_full(this)) != 0; }
uint32_t civ3::PlayerHash::bucket_for(int32_t key) { return civ3::game::player_hash_key_index(this, static_cast<uint32_t>(key)); }
