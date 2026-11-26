#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/name_list.h"

namespace civ3::ui {

gaddr<void> name_list_base_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);
gaddr<void> palette_list_base_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_list_base2_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);

uint32_t picture_list_add(rc::Cpu& c, NameList self, uint32_t id);
gaddr<void> arena_object_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_node_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_item_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);
gaddr<void> palette_item_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);
gaddr<void> picture_item_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_list_vbase_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::name_list_base_delete, name_list_base_delete);
CIV3_NATIVE(thiscall, civ3::ui::palette_list_base_delete, palette_list_base_delete);
CIV3_NATIVE(thiscall, civ3::ui::name_list_base2_delete, name_list_base2_delete);
CIV3_NATIVE(thiscall, civ3::ui::picture_list_add, picture_list_add);
CIV3_NATIVE(thiscall, civ3::ui::arena_object_delete, arena_object_delete);
CIV3_NATIVE(thiscall, civ3::ui::name_node_delete, name_node_delete);
CIV3_NATIVE(thiscall, civ3::ui::name_item_delete, name_item_delete);
CIV3_NATIVE(thiscall, civ3::ui::palette_item_delete, palette_item_delete);
CIV3_NATIVE(thiscall, civ3::ui::picture_item_delete, picture_item_delete);
CIV3_NATIVE(thiscall, civ3::ui::name_list_vbase_delete, name_list_vbase_delete);
