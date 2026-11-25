// The landmasses and the map's lists of them (civ3/game/continents.cpp).
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"

namespace civ3::continent {

// The constructor: the DataIO's, the vtables, "CONT", land of no tiles, and
// the record's block of both fields.
Continent construct(rc::Cpu& c, Continent self);
// Land where `water` is 0, of no tiles.
void reset(rc::Cpu& c, Continent self, int32_t water);
// The CONT record read from `file`, its length first. Returns fseek's
// result.
int32_t read(rc::Cpu& c, Continent self, gaddr<CrtFile> file);

} // namespace civ3::continent

// What a landmass shares with the map's buildings and victory locations,
// which are laid out as it is.
namespace civ3::map_object {

// The list item's vtable put back, then the DataIO's destructor.
void destruct(rc::Cpu& c, Continent self);
// The destructor, and the object deleted where bit 0 of `flags` is set.
Continent scalar_deleting_destructor(rc::Cpu& c, Continent self, uint32_t flags);
// The landmass's vector deleting destructor: an array of them where bit 1
// of `flags` is set, else the one; deleted where bit 0 is.
Continent vector_deleting_destructor(rc::Cpu& c, Continent self, uint32_t flags);
// Its list item's slot 0: the vector deleting destructor of the landmass the
// item `item` is part of.
Continent continent_item_delete(rc::Cpu& c, uint32_t item, uint32_t flags);
// The scalar deleting destructor of the object whose list item `item` is.
Continent item_delete(rc::Cpu& c, uint32_t item, uint32_t flags);
// The DataIO's record size.
int32_t record_size(rc::Cpu& c, Continent self);

} // namespace civ3::map_object

namespace civ3::map {

// A new landmass in the list by id, its id written to `id_out` where that is
// not null. Returns it, or none where its allocation failed.
Continent landmass_list_add(rc::Cpu& c, IdList list, gaddr<int32_t> id_out);
// The array by a tile's `landmass` made anew for the landmasses the map
// counts, `count` kept as their count (stored_continent_count).
void make_continents(rc::Cpu& c, Map map, int32_t count);
// Slot 0x1c: no array of landmasses, none counted, and largest_sea -1.
void clear_continents(rc::Cpu& c, Map map);
// Slot 0x18: a copy of the landmass added to the list; returns it.
Continent add_continent(rc::Cpu& c, Map map, Continent from);
// The list copied into a new array and emptied.
void finish_continents(rc::Cpu& c, Map map);
// Slot 0x20: the landmasses put in the order of `order`, the first sea kept
// as the largest where the map has none.
void reorder_continents(rc::Cpu& c, Map map, gaddr<int32_t> order);

} // namespace civ3::map

namespace civ3::game {

// The game's array of a value per landmass, made anew of `count` zeros.
void resize_continents(rc::Cpu& c, Game game, int32_t count);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::continent::construct, continent_construct);
CIV3_NATIVE(thiscall, civ3::continent::reset, continent_reset);
CIV3_NATIVE(thiscall, civ3::continent::read, continent_read);
CIV3_NATIVE(thiscall, civ3::map_object::destruct, map_object_destruct);
CIV3_NATIVE(thiscall, civ3::map_object::scalar_deleting_destructor, map_object_scalar_deleting_destructor);
CIV3_NATIVE(thiscall, civ3::map_object::vector_deleting_destructor, continent_vector_deleting_destructor);
CIV3_NATIVE(thiscall, civ3::map_object::continent_item_delete, continent_item_delete);
CIV3_NATIVE(thiscall, civ3::map_object::item_delete, victory_location_item_delete);
CIV3_NATIVE(thiscall, civ3::map_object::record_size, map_object_record_size);
CIV3_NATIVE(thiscall, civ3::map::landmass_list_add, landmass_list_add);
CIV3_NATIVE(thiscall, civ3::map::make_continents, map_make_continents);
CIV3_NATIVE(thiscall, civ3::map::clear_continents, map_clear_continents);
CIV3_NATIVE(thiscall, civ3::map::add_continent, map_add_continent);
CIV3_NATIVE(thiscall, civ3::map::finish_continents, map_finish_continents);
CIV3_NATIVE(thiscall, civ3::map::reorder_continents, map_reorder_continents);
CIV3_NATIVE(thiscall, civ3::game::resize_continents, game_resize_continents);
CIV3_HAND_WRITTEN(colony_item_delete);
CIV3_HAND_WRITTEN(airfield_item_delete);
CIV3_HAND_WRITTEN(outpost_item_delete);
CIV3_HAND_WRITTEN(radar_tower_item_delete);
