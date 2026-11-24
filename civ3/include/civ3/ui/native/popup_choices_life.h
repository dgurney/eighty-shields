#pragma once

#include "civ3/ui/popup.h"

namespace civ3::ui {

void destruct_popup_choices_members(rc::Cpu& c, uint32_t depth, PopupChoicesStorage self,
                                    bool inlined_radio_list = false);
void popup_choices_destruct_members(rc::Cpu& c, Form form);
void popup_choices_destruct(rc::Cpu& c, PopupChoicesStorage self);
PopupChoicesStorage popup_choices_delete(rc::Cpu& c, Form form, uint32_t flags);
PopupChoicesStorage popup_choices_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
PopupChoicesStorage popup_choices_part_delete(rc::Cpu& c, ListBoxBase part, uint32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::popup_choices_destruct_members, popup_choices_destruct_members);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_destruct, popup_choices_destruct);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_delete, popup_choices_delete);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_surface_delete, popup_choices_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::popup_choices_part_delete, popup_choices_part_delete);
