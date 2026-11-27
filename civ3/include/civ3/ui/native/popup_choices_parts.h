#pragma once

#include "civ3/ui/popup.h"

namespace civ3::ui {

PopupChoicesStorage popup_choices_construct(PopupChoicesStorage self, uint32_t most_derived);
uint32_t popup_choices_set_kind(PopupChoicesStorage self, uint32_t kind, Window parent, int32_t x, int32_t y, uint32_t flags);
uint32_t attach_popup_choices(PopupChoicesStorage self, Window parent, int32_t x, int32_t y, uint32_t flags, uint32_t no_choice);
uint32_t popup_choices_measure(PopupChoicesStorage self);
uint32_t popup_choices_count(PopupChoicesStorage self);
uint32_t popup_choices_set_allocation(PopupChoicesStorage self, int32_t bytes);
uint32_t popup_choices_set_arena(PopupChoicesStorage self, gaddr<Arena> arena);

} // namespace civ3::ui

