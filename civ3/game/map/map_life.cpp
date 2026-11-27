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
#include "civ3/ui/map_renderer.h"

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
using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;

void free_resource_counts(const Map& self) {
	if (!self.resource_counts()) return;
	civ3::crt::operator_delete(gaddr<void>(self.resource_counts().get()));
	self.resource_counts().set(0);
}

MapBuilding construct_building(MapBuilding building, civ3::Vtable vtable, civ3::Vtable item_vtable, const char* fourcc, const civ3::SavedRange<MapBuilding>& block) {
	const DataIO io = building.io();
	civ3::engine::dataio_construct(io);
	building.item_vtable() = CIV3_VTABLE(list_item_vtable);
	io.vtable() = vtable;
	building.item_vtable() = item_vtable;
	io.fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(fourcc), true);
	io.set_block(building, block);
	return building;
}

} // namespace

namespace civ3::map {

void destruct(Map self) {
	const MapRenderer renderer = civ3::cast<MapRenderer>(self.renderer());
	// Inlines renderer teardown after freeing resource sprites (0x005dc3cf).
	renderer.vtable() = CIV3_VTABLE(map_renderer_vtable);
	ui::map_renderer_free_resource_sprites(renderer);
	ui::destroy_map_renderer_sprites(renderer);
	landmass_list::destruct(self.landmasses());
	engine::dataio_destruct(self ? self.world_record() : DataIO(0));
	base_destruct(self);
}

void free_all(Map self) {
	free_resource_counts(self);
	self.free_tiles();
	self.clear_continents();
}

void base_destruct(Map self) {
	self.vtable() = CIV3_VTABLE(map_base_vtable);
	free_resource_counts(self);
	self.free_tiles();
}

Map base_scalar_deleting_destructor(Map self, uint32_t flags) {
	base_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

void base_free(Map self) {
	free_resource_counts(self);
	self.free_tiles();
}

Map scalar_deleting_destructor(Map self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

Map io_delete(civ3::DataIO io, uint32_t flags) {
	return scalar_deleting_destructor(civ3::containing<Map>(io, uint32_t{offsetof(Map::Layout, world_record)}), flags);
}

} // namespace civ3::map

namespace civ3::landmass_list {

void destruct(IdList self) {
	self.vtable() = CIV3_VTABLE(landmass_list_vtable);
	if (!self.slots()) return;
	self.free_head() = -1;
	self.free_count() = 0;
	self.last() = -1;
	for (int32_t i = 0; i < self.capacity(); ++i) {
		const IdSlot slot = self.slots()[static_cast<uint32_t>(i)];
		slot.next_free() = -1;
		if (const gaddr<IdItem> item = slot.item()) IdItem(item).delete_with(1);
		slot.item() = 0;
	}
	crt::operator_delete(gaddr<void>(self.slots().get()));
	self.slots().set(0);
}

IdList delete_with(IdList self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

} // namespace civ3::landmass_list

// 0x005da860..0x005dbce0
civ3::MapBuilding civ3::game::colony_construct(MapBuilding building) {
	return construct_building(building, CIV3_VTABLE(colony_vtable), CIV3_VTABLE(colony_item_vtable), ::source_literals::str_clny.get(), civ3::map_building_block);
}
civ3::MapBuilding civ3::game::airfield_construct(MapBuilding building) {
	building.airlifted() = 0;
	return construct_building(building, CIV3_VTABLE(airfield_vtable), CIV3_VTABLE(airfield_item_vtable), ::source_literals::str_aibs.get(), civ3::airbase_block);
}
civ3::MapBuilding civ3::game::outpost_construct(MapBuilding building) {
	return construct_building(building, CIV3_VTABLE(outpost_vtable), CIV3_VTABLE(outpost_item_vtable), ::source_literals::str_outp.get(), civ3::map_building_block);
}
civ3::MapBuilding civ3::game::radar_tower_construct(MapBuilding building) {
	return construct_building(building, CIV3_VTABLE(radar_tower_vtable), CIV3_VTABLE(radar_tower_item_vtable), ::source_literals::str_radt.get(), civ3::map_building_block);
}
civ3::MapBuilding civ3::game::victory_location_construct(MapBuilding building) {
	building.owner_word() = -1;
	return construct_building(building, CIV3_VTABLE(victory_location_vtable), CIV3_VTABLE(victory_location_item_vtable), ::civ3::source_literals::str_vloc.get(), civ3::map_building_block);
}
