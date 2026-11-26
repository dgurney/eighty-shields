#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/game_popup.h"

namespace civ3::ui {
GamePopup game_popup_surface_delete(rc::Cpu& c, Surface self, uint32_t flags);
GamePopup game_popup_delete(rc::Cpu& c, GamePopup self, uint32_t flags);
GamePopup popup_surface_delete(rc::Cpu& c, Surface self, uint32_t flags);
GamePopup popup_delete(rc::Cpu& c, GamePopup self, uint32_t flags);

GamePopup game_popup_construct(rc::Cpu& c, GamePopup self);
uint32_t popup_slot_1ac(rc::Cpu& c, uint32_t unused_self, uint32_t unused_arg_0);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::game_popup_construct, game_popup_construct);
CIV3_NATIVE(thiscall, civ3::ui::popup_slot_1ac, popup_slot_1ac);

CIV3_NATIVE(thiscall, civ3::ui::popup_delete, popup_delete);
CIV3_NATIVE(thiscall, civ3::ui::popup_surface_delete, popup_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_delete, game_popup_delete);
CIV3_NATIVE(thiscall, civ3::ui::game_popup_surface_delete, game_popup_surface_delete);
