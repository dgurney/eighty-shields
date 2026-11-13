// The constructors of the map's objects of the players' lists: the colonies,
// airbases, outposts, radar towers and victory locations (0x005da860 to
// 0x005dbce0). Each is a DataIO with a list item at 0x1c, whose record is
// the block from 0x20: three dwords, an airbase's four, the last a byte
// that it clears, and a victory location's last -1.

#include "civ3/engine/dataio.h"
#include "civ3/game/id_list.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);

namespace {

using civ3::DataIO;

uint32_t construct(rc::Cpu& c, uint32_t depth, uint32_t vtable, uint32_t item_vtable, uint32_t fourcc, uint32_t last) {
	const uint32_t self = c.ecx;
	const DataIO io(c, self);
	civ3::method_at(c, depth, civ3_dataio_construct, self);
	rc::wr32(c.mem, self + civ3::IdList::item_base, civ3::globals::list_item_vtable);
	io.vtable() = vtable;
	rc::wr32(c.mem, self + civ3::IdList::item_base, item_vtable);
	io.fourcc() = civ3::import_at(c, depth, civ3::imports::mmioStringToFOURCCA, {fourcc, DataIO::mmio_toupper});
	io.set_block(c, self + 0x20, self + last, 4);
	return self;
}

} // namespace

CIV3_THISCALL(colony_construct, 0) {
	return construct(c, 0x14, civ3::globals::colony_vtable, civ3::globals::colony_item_vtable, civ3::globals::str_clny, 0x2c);
}
CIV3_THISCALL(airfield_construct, 0) {
	rc::wr8(c.mem, c.ecx + 0x30, 0);
	return construct(c, 0x18, civ3::globals::airfield_vtable, civ3::globals::airfield_item_vtable, civ3::globals::str_aibs, 0x30);
}
CIV3_THISCALL(outpost_construct, 0) {
	return construct(c, 0x14, civ3::globals::outpost_vtable, civ3::globals::outpost_item_vtable, civ3::globals::str_outp, 0x2c);
}
CIV3_THISCALL(radar_tower_construct, 0) {
	return construct(c, 0x14, civ3::globals::radar_tower_vtable, civ3::globals::radar_tower_item_vtable, civ3::globals::str_radt,
	                 0x2c);
}
CIV3_THISCALL(victory_location_construct, 0) {
	rc::wr32(c.mem, c.ecx + 0x2c, 0xffffffff);
	return construct(c, 0x18, civ3::globals::victory_location_vtable, civ3::globals::victory_location_item_vtable,
	                 civ3::globals::str_vloc, 0x2c);
}
