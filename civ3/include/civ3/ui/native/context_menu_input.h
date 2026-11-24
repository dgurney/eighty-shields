#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/context_menu.h"

namespace civ3::ui {

void context_menu_draw(rc::Cpu& c, civ3::ContextMenu self);
void context_menu_draw_item(rc::Cpu& c, ContextMenu self, int32_t index, uint32_t blit);

void context_menu_change_chosen(rc::Cpu& c, ContextMenu self, int32_t old, int32_t chosen);
void context_menu_hover(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_move(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_down(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_up(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_right_down(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_right_up(rc::Cpu& c, ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_key_down(rc::Cpu& c, ContextMenu self, int32_t ch, uint32_t key);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::context_menu_draw, context_menu_draw);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_draw_item, context_menu_draw_item);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_change_chosen, context_menu_change_chosen);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_hover, context_menu_hover);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_mouse_move, context_menu_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_mouse_down, context_menu_mouse_down);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_mouse_up, context_menu_mouse_up);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_right_down, context_menu_right_down);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_right_up, context_menu_right_up);
CIV3_NATIVE(thiscall, civ3::ui::context_menu_key_down, context_menu_key_down);
