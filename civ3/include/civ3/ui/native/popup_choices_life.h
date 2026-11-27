#pragma once

#include "civ3/ui/popup.h"

namespace civ3::ui {

void destruct_popup_choices_members(PopupChoicesStorage self, bool inlined_radio_list = false);
void popup_choices_destruct_members(Form form);
void popup_choices_destruct(PopupChoicesStorage self);
PopupChoicesStorage popup_choices_delete(Form form, uint32_t flags);
PopupChoicesStorage popup_choices_surface_delete(Surface surface, uint32_t flags);
PopupChoicesStorage popup_choices_part_delete(ListBoxBase part, uint32_t flags);

} // namespace civ3::ui

