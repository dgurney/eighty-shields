#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/interface_art.h"

namespace civ3::ui {

civ3::ImprovementArt improvement_art_construct(rc::Cpu& c, civ3::ImprovementArt art);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::improvement_art_construct, improvement_art_construct);
