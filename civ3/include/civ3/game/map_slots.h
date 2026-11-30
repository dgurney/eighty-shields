#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::map {

bool allocate_tiles(Map* map, uint32_t count);
uint32_t allocate_tiles_for_size(Map* map);
int32_t city_site_value(Map* map, int32_t x, int32_t y);
uint32_t progress_step(Map* map);
void free_tiles(Map* map);
uint8_t zoomed(Map* map);
Tile* tile_xy_forward(Map* map, int32_t x, int32_t y);
bool make_tiles(Map* map, gaddr<Tile*> tiles);
uint32_t base_make_tiles(Map* map, gaddr<Tile*> tiles);
uint8_t base_prepare_generation(Map* map);
uint8_t prepare_generation(Map* map);
int32_t resource_count(Map* map, int32_t resource);
void set_resource_count(Map* map, int32_t resource, int32_t count);
void alloc_resource_counts(Map* map);
int32_t continent_count_of(Map* map);
uint32_t scenario_record_of(Map* map, uint32_t tag, int32_t index, gaddr<gaddr<void>> out);

} // namespace civ3::map
