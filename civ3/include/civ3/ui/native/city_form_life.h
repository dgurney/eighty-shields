#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/city_form.h"

namespace civ3::ui {

uint32_t city_form_static_initialize();
void city_form_static_destroy();
uint32_t city_form_poll(civ3::CityForm self);
gaddr<ScrollBar> tagged_list_box_slot_18(Form base);
uint32_t tagged_list_box_slot_58(Form base);
uint32_t tagged_list_box_part_paint(ListBoxBase base);

} // namespace civ3::ui

