// Map/landmass-list lifetimes and map building constructors.

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map_life.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/game/interface.h"

namespace {
namespace source_literals {

CIV3_STRING(str_aibs, "aibs");
CIV3_STRING(str_clny, "Clny");
CIV3_STRING(str_outp, "outp");
CIV3_STRING(str_radt, "radt");

} // namespace source_literals
} // namespace

namespace {

using civ3::DataIO;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;

void free_resource_counts(Map* self) {
	if (!self->resource_counts) return;
	civ3::crt::operator_delete(static_cast<void*>(self->resource_counts));
	self->resource_counts = 0;
}

} // namespace

void civ3::Map::destruct() {
	Map* self = this;
	// Inlines renderer teardown after freeing resource sprites (0x005dc3cf).
	civ3::game::the_interface().free_map_renderer(self);
	self->landmasses.destruct();
	engine::dataio_destruct(static_cast<WorldRecord*>(self));
	self->base_destruct();
}

void civ3::Map::free_all() {
	Map* self = this;
	free_resource_counts(self);
	self->free_tiles();
	self->clear_continents();
}

// The base's destructor: from here the map is its base, whose methods its
// calls reach.
void civ3::Map::base_destruct() {
	Map* self = this;
	free_resource_counts(self);
	self->MapBase::free_tiles();
}

Map* civ3::Map::base_scalar_deleting_destructor(uint32_t flags) {
	Map* self = this;
	self->base_destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

void civ3::Map::base_free() {
	Map* self = this;
	free_resource_counts(self);
	self->free_tiles();
}

Map* civ3::Map::scalar_deleting_destructor(uint32_t flags) {
	Map* self = this;
	self->destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

civ3::DataIO* civ3::WorldRecord::delete_this(uint32_t flags) {
	civ3::DataIO* io = static_cast<civ3::DataIO*>(this);
	return static_cast<Map*>(static_cast<WorldRecord*>(io))->scalar_deleting_destructor(flags);
}

void civ3::LandmassList::destruct() {
	LandmassList* self = this;
	if (!self->slots) return;
	self->free_head = -1;
	self->free_count = 0;
	self->last = -1;
	for (int32_t i = 0; i < self->capacity; ++i) {
		IdSlot* slot = &self->slots[i];
		slot->next_free = -1;
		if (IdItem* item = slot->item) static_cast<IdItem*>(item)->delete_with(1);
		slot->item = 0;
	}
	crt::operator_delete(static_cast<void*>(self->slots));
	self->slots = 0;
}

void civ3::LandmassList::delete_with(uint32_t flags) {
	LandmassList* self = this;
	self->destruct();
	if (flags & 1) crt::operator_delete(self);
}

// A map building: its DataIO and list-item bases, then its class's FOURCC
// and block.
civ3::MapBuilding::MapBuilding(const char* code, const SavedRange<MapBuilding>& block) {
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(code), true);
	set_block(this, block);
}

// 0x005da860..0x005dbce0
civ3::Colony::Colony() : MapBuilding(::source_literals::str_clny.get(), civ3::map_building_block) {}
civ3::Airfield::Airfield() : MapBuilding(::source_literals::str_aibs.get(), civ3::airbase_block) {
	airlifted = 0;
}
civ3::Outpost::Outpost() : MapBuilding(::source_literals::str_outp.get(), civ3::map_building_block) {}
civ3::RadarTower::RadarTower() : MapBuilding(::source_literals::str_radt.get(), civ3::map_building_block) {}
civ3::VictoryLocation::VictoryLocation()
    : MapBuilding(::civ3::source_literals::str_vloc.get(), civ3::map_building_block) {
	owner_word = -1;
}
civ3::MapBuilding* civ3::game::colony_construct(MapBuilding* building) { return new (building) Colony; }
civ3::MapBuilding* civ3::game::airfield_construct(MapBuilding* building) { return new (building) Airfield; }
civ3::MapBuilding* civ3::game::outpost_construct(MapBuilding* building) { return new (building) Outpost; }
civ3::MapBuilding* civ3::game::radar_tower_construct(MapBuilding* building) { return new (building) RadarTower; }
civ3::MapBuilding* civ3::game::victory_location_construct(MapBuilding* building) { return new (building) VictoryLocation; }
