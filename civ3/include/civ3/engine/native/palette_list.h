#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

void palette_manager_shutdown(rc::Cpu& c);
uint32_t palette_manager_init(rc::Cpu& c);
uint32_t palette_primary_initialize(rc::Cpu& c);
uint32_t palette_primary_construct(rc::Cpu& c);
uint32_t palette_primary_register(rc::Cpu& c);
void palette_primary_destruct(rc::Cpu& c);
uint32_t palette_secondary_initialize(rc::Cpu& c);
uint32_t palette_secondary_construct(rc::Cpu& c);
uint32_t palette_secondary_register(rc::Cpu& c);
void palette_secondary_destruct(rc::Cpu& c);
uint32_t palette_list_global_initialize(rc::Cpu& c);
uint32_t palette_list_global_construct(rc::Cpu& c);
uint32_t palette_list_global_register(rc::Cpu& c);
void palette_list_global_destruct(rc::Cpu& c);
uint32_t sprite_global_initialize(rc::Cpu& c);
uint32_t sprite_global_construct(rc::Cpu& c);
uint32_t sprite_global_register(rc::Cpu& c);
void sprite_global_destruct(rc::Cpu& c);
uint32_t palette_list_fill_item(rc::Cpu& c, civ3::PaletteList list, civ3::PaletteListItem item);
void palette_list_free_item(rc::Cpu& c, PaletteList list, civ3::PaletteListItem item);

uint32_t palette_list_add(rc::Cpu& c, PaletteList list, uint32_t id);

PaletteList palette_list_construct(rc::Cpu& c, PaletteList list, uint32_t construct_base);

PaletteListNode palette_list_node_construct(rc::Cpu& c, PaletteListNode node, uint32_t construct_base);
PaletteListItem palette_list_item_construct(rc::Cpu& c, PaletteListItem item, uint32_t construct_base);
void palette_list_destruct(rc::Cpu& c, ArenaVirtualBase base);
PaletteList palette_list_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::palette_manager_shutdown, palette_manager_shutdown);
CIV3_NATIVE(cdecl, civ3::engine::palette_manager_init, palette_manager_init);
CIV3_NATIVE(cdecl, civ3::engine::palette_primary_initialize, palette_primary_initialize);
CIV3_NATIVE(cdecl, civ3::engine::palette_primary_construct, palette_primary_construct);
CIV3_NATIVE(cdecl, civ3::engine::palette_primary_register, palette_primary_register);
CIV3_NATIVE(cdecl, civ3::engine::palette_primary_destruct, palette_primary_destruct);
CIV3_NATIVE(cdecl, civ3::engine::palette_secondary_initialize, palette_secondary_initialize);
CIV3_NATIVE(cdecl, civ3::engine::palette_secondary_construct, palette_secondary_construct);
CIV3_NATIVE(cdecl, civ3::engine::palette_secondary_register, palette_secondary_register);
CIV3_NATIVE(cdecl, civ3::engine::palette_secondary_destruct, palette_secondary_destruct);
CIV3_NATIVE(cdecl, civ3::engine::palette_list_global_initialize, palette_list_global_initialize);
CIV3_NATIVE(cdecl, civ3::engine::palette_list_global_construct, palette_list_global_construct);
CIV3_NATIVE(cdecl, civ3::engine::palette_list_global_register, palette_list_global_register);
CIV3_NATIVE(cdecl, civ3::engine::palette_list_global_destruct, palette_list_global_destruct);
CIV3_NATIVE(cdecl, civ3::engine::sprite_global_initialize, sprite_global_initialize);
CIV3_NATIVE(cdecl, civ3::engine::sprite_global_construct, sprite_global_construct);
CIV3_NATIVE(cdecl, civ3::engine::sprite_global_register, sprite_global_register);
CIV3_NATIVE(cdecl, civ3::engine::sprite_global_destruct, sprite_global_destruct);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_fill_item, palette_list_fill_item);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_free_item, palette_list_free_item);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_add, palette_list_add);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_construct, palette_list_construct);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_node_construct, palette_list_node_construct);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_item_construct, palette_list_item_construct);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_destruct, palette_list_destruct);
CIV3_NATIVE(thiscall, civ3::engine::palette_list_delete, palette_list_delete);
