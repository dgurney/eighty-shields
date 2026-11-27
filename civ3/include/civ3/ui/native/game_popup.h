#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/game_popup.h"

namespace civ3::ui {
GamePopup game_popup_surface_delete(Surface self, uint32_t flags);
GamePopup game_popup_delete(GamePopup self, uint32_t flags);
GamePopup popup_surface_delete(Surface self, uint32_t flags);
GamePopup popup_delete(GamePopup self, uint32_t flags);

GamePopup game_popup_construct(GamePopup self);
uint32_t popup_slot_1ac(uint32_t unused_self, uint32_t unused_arg_0);

} // namespace civ3::ui

