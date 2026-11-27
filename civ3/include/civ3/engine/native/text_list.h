#pragma once

#include "civ3/ui/name_list.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t text_list_fill_item(civ3::NameList list, civ3::PictureItem item);

uint32_t text_list_free_item(civ3::NameList list, civ3::PictureItem item);

} // namespace civ3::engine

