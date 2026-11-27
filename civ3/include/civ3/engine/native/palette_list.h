#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

void palette_manager_shutdown();
uint32_t palette_manager_init();
uint32_t palette_primary_initialize();
Palette palette_primary_construct();
uint32_t palette_primary_register();
void palette_primary_destruct();
uint32_t palette_secondary_initialize();
Palette palette_secondary_construct();
uint32_t palette_secondary_register();
void palette_secondary_destruct();
uint32_t palette_list_global_initialize();
PaletteList palette_list_global_construct();
uint32_t palette_list_global_register();
void palette_list_global_destruct();
uint32_t sprite_global_initialize();
Sprite sprite_global_construct();
uint32_t sprite_global_register();
void sprite_global_destruct();
uint32_t palette_list_fill_item(civ3::PaletteList list, civ3::PaletteListItem item);
void palette_list_free_item(PaletteList list, civ3::PaletteListItem item);

uint32_t palette_list_add(PaletteList list, uint32_t id);

PaletteList palette_list_construct(PaletteList list, uint32_t construct_base);

PaletteListNode palette_list_node_construct(PaletteListNode node, uint32_t construct_base);
PaletteListItem palette_list_item_construct(PaletteListItem item, uint32_t construct_base);
void palette_list_destruct(ArenaVirtualBase base);
PaletteList palette_list_delete(ArenaVirtualBase base, uint32_t flags);

} // namespace civ3::engine

