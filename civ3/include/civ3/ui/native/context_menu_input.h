#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/context_menu.h"

namespace civ3::ui {

void context_menu_draw(civ3::ContextMenu self);
void context_menu_draw_item(ContextMenu self, int32_t index, uint32_t blit);

void context_menu_change_chosen(ContextMenu self, int32_t old, int32_t chosen);
void context_menu_hover(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_move(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_down(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_mouse_up(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_right_down(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_right_up(ContextMenu self, int32_t x, int32_t y);
uint32_t context_menu_key_down(ContextMenu self, int32_t ch, uint32_t key);

} // namespace civ3::ui

