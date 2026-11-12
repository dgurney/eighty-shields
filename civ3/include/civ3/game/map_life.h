// The map's destructors and the landmass list's (civ3/game/map_life.cpp).
#pragma once

#include "civ3/game/map.h"
#include "civ3/native.h"

namespace civ3::map {

// The map's renderer (its art and surface), its landmass list, its WRLD
// record's DataIO and its base taken down.
void destruct(rc::Cpu& c, Map self);
// The destructor, and the map deleted where bit 0 of `flags` is set.
Map scalar_deleting_destructor(rc::Cpu& c, Map self, uint32_t flags);
// The scalar deleting destructor of the map whose WRLD record's DataIO is
// at `io` (the DataIO's vtable's slot 0).
Map io_delete(rc::Cpu& c, uint32_t io, uint32_t flags);

} // namespace civ3::map

namespace civ3::landmass_list {

// Its slots emptied, each item deleted through its own vtable, and freed.
void destruct(rc::Cpu& c, IdList self);

} // namespace civ3::landmass_list

CIV3_NATIVE(thiscall, civ3::map::destruct, map_destruct);
CIV3_NATIVE(thiscall, civ3::map::scalar_deleting_destructor, map_scalar_deleting_destructor);
CIV3_NATIVE(thiscall, civ3::map::io_delete, map_io_delete);
CIV3_NATIVE(thiscall, civ3::landmass_list::destruct, landmass_list_destruct);
