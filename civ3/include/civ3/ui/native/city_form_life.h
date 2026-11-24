#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/city_form.h"

namespace civ3::ui {

uint32_t city_form_static_initialize(rc::Cpu& c);
void city_form_static_destroy(rc::Cpu& c);
uint32_t city_form_poll(rc::Cpu& c, civ3::CityForm self);
uint32_t tagged_list_box_slot_18(rc::Cpu& c, uint32_t unused_self);
uint32_t tagged_list_box_slot_58(rc::Cpu& c, uint32_t unused_self);
uint32_t tagged_list_box_part_paint(rc::Cpu& c, uint32_t unused_self);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::city_form_static_initialize, city_form_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::city_form_static_destroy, city_form_static_destroy);
CIV3_NATIVE(thiscall, civ3::ui::city_form_poll, city_form_poll);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_18, tagged_list_box_slot_18);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_slot_58, tagged_list_box_slot_58);
CIV3_NATIVE(thiscall, civ3::ui::tagged_list_box_part_paint, tagged_list_box_part_paint);
