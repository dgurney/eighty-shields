// Map/landmass-list lifetimes and map building constructors.

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map_life.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/tile.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"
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

void free_resource_counts(civ3::MapBase* self) {
	if (!self->resource_counts) return;
	civ3::crt::operator_delete(static_cast<void*>(self->resource_counts));
	self->resource_counts = 0;
}

} // namespace

void civ3::Map::free_all() {
	Map* self = this;
	free_resource_counts(self);
	self->free_tiles();
	self->clear_continents();
}

// The base's destructor: from here the map is its base, whose methods its
// calls reach. The map's own (0x005dc3cf) has nothing of its own: its
// renderer's end (its resource sprites freed, then its sprites and surface),
// its landmasses' list's, and its DataIO's come as its members' and bases'.
civ3::MapBase::~MapBase() {
	MapBase* self = this;
	free_resource_counts(self);
	self->MapBase::free_tiles();
}

Map* civ3::Map::scalar_deleting_destructor(uint32_t flags) {
	Map* self = this;
	self->~Map();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

civ3::DataIO* civ3::WorldRecord::delete_this(uint32_t flags) {
	civ3::DataIO* io = static_cast<civ3::DataIO*>(this);
	return static_cast<Map*>(static_cast<WorldRecord*>(io))->scalar_deleting_destructor(flags);
}

civ3::LandmassList::~LandmassList() { delete_items(); }

void civ3::LandmassList::delete_with(uint32_t flags) {
	LandmassList* self = this;
	self->~LandmassList();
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
