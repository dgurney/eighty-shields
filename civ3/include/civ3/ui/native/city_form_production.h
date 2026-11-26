#pragma once

#include "civ3/guest/native.h"

namespace civ3 {
struct City;
}

namespace civ3::ui {

City city_form_queue_choose(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::city_form_queue_choose, city_form_queue_choose);
