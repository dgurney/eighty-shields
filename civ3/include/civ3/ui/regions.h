// Hit testing and tooltips over the engine's hit regions.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/engine/regions.h"

namespace civ3 {

struct Window;
struct DrawingFont;

namespace ui {
bool rect_contains(int32_t x, int32_t y, UiRect* rect);
int32_t region_map_at(RegionMap* map, int32_t x, int32_t y, uint32_t* id, uint32_t* detail);
int32_t region_map_at_rect(RegionMap* map, int32_t x, int32_t y, uint32_t* id, uint32_t* detail, UiRect* rect);
RegionEntry* region_entry_construct(RegionEntry* entry);
void region_entry_clear(RegionEntry* entry);
void region_entry_destruct(RegionEntry* entry);
void* region_entry_delete(RegionEntry* entry, uint8_t flags);
void region_map_initialize(RegionMap* map);
void region_map_clear(RegionMap* map);
RegionMap* table_construct(RegionMap* map);
void table_destruct(RegionMap* map);
void region_map_reset(RegionMap* map, uint32_t capacity);
void region_map_grow(RegionMap* map);
int32_t region_map_add(RegionMap* map, int32_t id, int32_t detail, int32_t x, int32_t y, int32_t width, int32_t height, const char* tooltip);

void region_map_show_tip(RegionMap* map, int32_t index);
void region_map_hover(RegionMap* map, int32_t id, int32_t detail, Window* owner);
void region_map_hide_tip(RegionMap* map);
// The hover timer's method, its words the index and the map; what it
// returns nothing reads.
uint32_t region_map_timer(Word index, Word map);
RegionMap* table_delete(RegionMap* map, uint8_t flags);
} // namespace ui
} // namespace civ3
