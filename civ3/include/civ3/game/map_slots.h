// The map's vtable's small slots (civ3/game/map_slots.cpp).
#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// Slot 0x00: the tiles made for `count` (unknown_160 its square root), or
// kept and reset to ocean where the map has as many.
bool allocate_tiles(rc::Cpu& c, Map map, uint32_t count);
// Slot 0x04: slot 0 for half the map's width times its height.
uint32_t allocate_tiles_for_size(rc::Cpu& c, Map map);
// Slot 0x08: the game's value of (x, y) as a city site of no player, fussy.
int32_t city_site_value(rc::Cpu& c, Map map, int32_t x, int32_t y);
// Slot 0x0c: a step of the main interface's progress bar.
uint32_t progress_step(rc::Cpu& c, Map map);
// Slot 0x10: the tiles deleted.
void free_tiles(rc::Cpu& c, Map map);
// Slot 0x28: whether the map is shown zoomed out (map_zoomed).
uint8_t zoomed(rc::Cpu& c, Map map);
// Slot 0x2c: the tile at (x, y), through slot 0x30.
Tile tile_xy_forward(rc::Cpu& c, Map map, int32_t x, int32_t y);
// Slot 0x4c: a tile made for each of the map's into `tiles`; the base's a
// tile's base.
bool make_tiles(rc::Cpu& c, Map map, gaddr<gaddr<Tile>> tiles);
uint32_t base_make_tiles(rc::Cpu& c, Map map, gaddr<gaddr<Tile>> tiles);
// Slot 0x50: the base's preparation for a new map (its resources' counts
// cleared, its tiles made: true where they could not be), then the trade
// network's set-up.
uint8_t base_prepare_generation(rc::Cpu& c, Map map);
uint8_t prepare_generation(rc::Cpu& c, Map map);
// The count of the tiles of a resource, unchecked, and its setter.
int32_t resource_count(rc::Cpu& c, Map map, int32_t resource);
void set_resource_count(rc::Cpu& c, Map map, int32_t resource, int32_t count);
// The counts made anew from the tiles.
void alloc_resource_counts(rc::Cpu& c, Map map);
// Slot 0x88: continent_count.
int32_t continent_count_of(rc::Cpu& c, Map map);
// Slot 0x8c: the scenario's record lookup.
uint32_t scenario_record_of(rc::Cpu& c, Map map, uint32_t tag, int32_t index, gaddr<gaddr<void>> out);

} // namespace civ3::map

CIV3_NATIVE(thiscall, civ3::map::allocate_tiles, map_allocate_tiles);
CIV3_NATIVE(thiscall, civ3::map::allocate_tiles_for_size, map_allocate_tiles_for_size);
CIV3_NATIVE(thiscall, civ3::map::base_prepare_generation, map_base_prepare_generation);
CIV3_NATIVE(thiscall, civ3::map::city_site_value, map_city_site_value);
CIV3_NATIVE(thiscall, civ3::map::progress_step, map_progress_step);
CIV3_NATIVE(thiscall, civ3::map::free_tiles, map_free_tiles);
CIV3_NATIVE(thiscall, civ3::map::zoomed, map_zoomed_slot);
CIV3_NATIVE(thiscall, civ3::map::tile_xy_forward, map_tile_xy_forward);
CIV3_NATIVE(thiscall, civ3::map::make_tiles, map_make_tiles);
CIV3_NATIVE(thiscall, civ3::map::base_make_tiles, map_base_make_tiles);
CIV3_NATIVE(thiscall, civ3::map::prepare_generation, map_prepare_generation);
CIV3_NATIVE(thiscall, civ3::map::resource_count, map_resource_count);
CIV3_NATIVE(thiscall, civ3::map::set_resource_count, map_set_resource_count);
CIV3_NATIVE(thiscall, civ3::map::alloc_resource_counts, map_alloc_resource_counts);
CIV3_NATIVE(thiscall, civ3::map::continent_count_of, map_continent_count);
CIV3_NATIVE(thiscall, civ3::map::scenario_record_of, map_scenario_record);
