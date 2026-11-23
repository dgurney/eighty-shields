// The constructors of the map's objects of the players' lists: the colonies,
// airbases, outposts, radar towers and victory locations (0x005da860 to
// 0x005dbce0). Each is a DataIO with a list item at 0x1c, whose record is
// the block from 0x20: three dwords, an airbase's four, the last a byte
// that it clears, and a victory location's last -1.

#include "civ3/guest/view.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/id_list.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(dataio_construct);

namespace {

using civ3::DataIO;
using civ3::MapBuilding;

uint32_t construct(rc::Cpu& c, uint32_t depth, uint32_t vtable, uint32_t item_vtable, uint32_t fourcc,
                   const civ3::SavedRange<MapBuilding>& block) {
	const MapBuilding b(c, c.ecx);
	const DataIO io(c, b.addr);
	civ3::method_at(c, depth, civ3_dataio_construct, b.addr);
	b.item_vtable() = civ3::globals::list_item_vtable;
	io.vtable() = vtable;
	b.item_vtable() = item_vtable;
	io.fourcc() = civ3::record_code(c.mem + fourcc, true);
	io.set_block(c, b, block);
	return b.addr;
}

} // namespace

CIV3_THISCALL(colony_construct, 0) {
	return construct(c, 0x14, civ3::globals::colony_vtable, civ3::globals::colony_item_vtable, civ3::globals::str_clny,
	                 civ3::map_building_block);
}
CIV3_THISCALL(airfield_construct, 0) {
	MapBuilding(c, c.ecx).airlifted() = 0;
	return construct(c, 0x18, civ3::globals::airfield_vtable, civ3::globals::airfield_item_vtable, civ3::globals::str_aibs,
	                 civ3::airbase_block);
}
CIV3_THISCALL(outpost_construct, 0) {
	return construct(c, 0x14, civ3::globals::outpost_vtable, civ3::globals::outpost_item_vtable, civ3::globals::str_outp,
	                 civ3::map_building_block);
}
CIV3_THISCALL(radar_tower_construct, 0) {
	return construct(c, 0x14, civ3::globals::radar_tower_vtable, civ3::globals::radar_tower_item_vtable, civ3::globals::str_radt,
	                 civ3::map_building_block);
}
CIV3_THISCALL(victory_location_construct, 0) {
	rc::wr32(c.mem, c.ecx + 0x2c, 0xffffffff);
	return construct(c, 0x18, civ3::globals::victory_location_vtable, civ3::globals::victory_location_item_vtable,
	                 civ3::globals::str_vloc, civ3::map_building_block);
}
