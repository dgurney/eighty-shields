// The constructors of the map's objects of the players' lists: the colonies,
// airbases, outposts, radar towers and victory locations (0x005da860 to
// 0x005dbce0). Each is a DataIO with a list item at 0x1c, whose record is
// the block from 0x20: three dwords, an airbase's four, the last a byte
// that it clears, and a victory location's last -1.

#include "civ3/engine/native/dataio.h"
#include "civ3/game/native/map_object_constructs.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/id_list.h"
#include "civ3/game/tile.h"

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
using civ3::MapBuilding;

MapBuilding construct(rc::Cpu& c, MapBuilding building, uint32_t depth, civ3::Vtable vtable,
                      civ3::Vtable item_vtable, const char* fourcc,
                      const civ3::SavedRange<MapBuilding>& block) {
	const DataIO io = building.io();
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, io);
	building.item_vtable() = CIV3_VTABLE(list_item_vtable).addr;
	io.vtable() = vtable.addr;
	building.item_vtable() = item_vtable.addr;
	io.fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(fourcc), true);
	io.set_block(c, building, block);
	return building;
}

} // namespace

civ3::MapBuilding civ3::game::colony_construct(rc::Cpu& c, MapBuilding building) {
	return construct(c, building, 0x14, CIV3_VTABLE(colony_vtable), CIV3_VTABLE(colony_item_vtable),
	                 ::source_literals::str_clny.get(), civ3::map_building_block);
}
CIV3_ADAPTER(colony_construct, civ3::game::colony_construct);

civ3::MapBuilding civ3::game::airfield_construct(rc::Cpu& c, MapBuilding building) {
	building.airlifted() = 0;
	return construct(c, building, 0x18, CIV3_VTABLE(airfield_vtable), CIV3_VTABLE(airfield_item_vtable),
	                 ::source_literals::str_aibs.get(), civ3::airbase_block);
}
CIV3_ADAPTER(airfield_construct, civ3::game::airfield_construct);

civ3::MapBuilding civ3::game::outpost_construct(rc::Cpu& c, MapBuilding building) {
	return construct(c, building, 0x14, CIV3_VTABLE(outpost_vtable), CIV3_VTABLE(outpost_item_vtable),
	                 ::source_literals::str_outp.get(), civ3::map_building_block);
}
CIV3_ADAPTER(outpost_construct, civ3::game::outpost_construct);

civ3::MapBuilding civ3::game::radar_tower_construct(rc::Cpu& c, MapBuilding building) {
	return construct(c, building, 0x14, CIV3_VTABLE(radar_tower_vtable), CIV3_VTABLE(radar_tower_item_vtable),
	                 ::source_literals::str_radt.get(), civ3::map_building_block);
}
CIV3_ADAPTER(radar_tower_construct, civ3::game::radar_tower_construct);

civ3::MapBuilding civ3::game::victory_location_construct(rc::Cpu& c, MapBuilding building) {
	building.owner_word() = -1;
	return construct(c, building, 0x18, CIV3_VTABLE(victory_location_vtable), CIV3_VTABLE(victory_location_item_vtable),
	                 ::civ3::source_literals::str_vloc.get(), civ3::map_building_block);
}
CIV3_ADAPTER(victory_location_construct, civ3::game::victory_location_construct);
