// The map's vtable's small slots (civ3/game/map_slots.cpp).
#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// Slot 0x00: the tiles made for `count` (unknown_160 its square root), or
// kept and reset to ocean where the map has as many.
bool allocate_tiles(Map map, uint32_t count);
// Slot 0x04: slot 0 for half the map's width times its height.
uint32_t allocate_tiles_for_size(Map map);
// Slot 0x08: the game's value of (x, y) as a city site of no player, fussy.
int32_t city_site_value(Map map, int32_t x, int32_t y);
// Slot 0x0c: a step of the main interface's progress bar.
uint32_t progress_step(Map map);
// Slot 0x10: the tiles deleted.
void free_tiles(Map map);
// Slot 0x28: whether the map is shown zoomed out (map_zoomed).
uint8_t zoomed(Map map);
// Slot 0x2c: the tile at (x, y), through slot 0x30.
Tile tile_xy_forward(Map map, int32_t x, int32_t y);
// Slot 0x4c: a tile made for each of the map's into `tiles`; the base's a
// tile's base.
bool make_tiles(Map map, gaddr<gaddr<Tile>> tiles);
uint32_t base_make_tiles(Map map, gaddr<gaddr<Tile>> tiles);
// Slot 0x50: the base's preparation for a new map (its resources' counts
// cleared, its tiles made: true where they could not be), then the trade
// network's set-up.
uint8_t base_prepare_generation(Map map);
uint8_t prepare_generation(Map map);
// The count of the tiles of a resource, unchecked, and its setter.
int32_t resource_count(Map map, int32_t resource);
void set_resource_count(Map map, int32_t resource, int32_t count);
// The counts made anew from the tiles.
void alloc_resource_counts(Map map);
// Slot 0x88: continent_count.
int32_t continent_count_of(Map map);
// Slot 0x8c: the scenario's record lookup.
uint32_t scenario_record_of(Map map, uint32_t tag, int32_t index, gaddr<gaddr<void>> out);

} // namespace civ3::map

