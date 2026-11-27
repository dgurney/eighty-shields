#pragma once

#include "civ3/ui/name_list.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t text_list_fill_item(rc::Cpu& c, civ3::NameList list, civ3::PictureItem item);

uint32_t text_list_free_item(rc::Cpu& c, civ3::NameList list, civ3::PictureItem item);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::text_list_fill_item, text_list_fill_item);
CIV3_NATIVE(thiscall, civ3::engine::text_list_free_item, text_list_free_item);
