#pragma once

#include "civ3/ui/popup.h"

namespace civ3::ui {

PopupChoicesStorage popup_choices_construct(rc::Cpu& c, PopupChoicesStorage self, uint32_t most_derived);
uint32_t popup_choices_set_kind(rc::Cpu& c, PopupChoicesStorage self, uint32_t kind, Window parent, int32_t x,
                                int32_t y, uint32_t flags);
uint32_t attach_popup_choices(rc::Cpu& c, PopupChoicesStorage self, Window parent, int32_t x, int32_t y,
                              uint32_t flags, uint32_t no_choice);
uint32_t popup_choices_measure(rc::Cpu& c, PopupChoicesStorage self);
uint32_t popup_choices_count(rc::Cpu& c, PopupChoicesStorage self);
uint32_t popup_choices_set_allocation(rc::Cpu& c, PopupChoicesStorage self, int32_t bytes);
uint32_t popup_choices_set_arena(rc::Cpu& c, PopupChoicesStorage self, gaddr<Arena> arena);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::popup_choices_construct, popup_choices_construct);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_set_kind, popup_choices_set_kind);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_measure, popup_choices_measure);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_count, popup_choices_count);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_set_allocation, popup_choices_set_allocation);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_set_arena, popup_choices_set_arena);
