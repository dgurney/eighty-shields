#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/name_list.h"

namespace civ3::ui {

gaddr<void> name_list_base_delete(ArenaVirtualBase base, uint32_t flags);
gaddr<void> palette_list_base_delete(ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_list_base2_delete(ArenaVirtualBase base, uint32_t flags);

uint32_t picture_list_add(NameList self, uint32_t id);
gaddr<void> arena_object_delete(ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_node_delete(ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_item_delete(ArenaVirtualBase base, uint32_t flags);
gaddr<void> palette_item_delete(ArenaVirtualBase base, uint32_t flags);
gaddr<void> picture_item_delete(ArenaVirtualBase base, uint32_t flags);
gaddr<void> name_list_vbase_delete(ArenaVirtualBase base, uint32_t flags);

} // namespace civ3::ui

