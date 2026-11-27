#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::ui {

civ3::ScrollBar scroll_bar_construct(civ3::ScrollBar self);
uint32_t scroll_bar_reset(civ3::ScrollBar self);
uint32_t scroll_bar_thumb_rect(civ3::ScrollBar self, civ3::UiRect rect);
void scroll_bar_release(civ3::ScrollBar self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void scroll_bar_drop(civ3::ScrollBar self, uint32_t unused_arg_0, uint32_t unused_arg_1);

void scroll_bar_destruct(ScrollBar self);
void scroll_bar_draw(ScrollBar self);
uint32_t scroll_bar_resize(ScrollBar self, int32_t width, int32_t height);
void scroll_bar_mouse_move(ScrollBar self, int32_t x, int32_t y);
void scroll_bar_press(ScrollBar self, int32_t x, int32_t y);
uint32_t scroll_bar_key(ScrollBar self, uint32_t character, uint32_t key);
uint32_t scroll_bar_arrow_repeat(ScrollBar self, uint32_t arrow);
void scroll_bar_arrow_click(ScrollBar self, uint32_t arrow);

uint32_t scroll_bar_create(ScrollBar self, int32_t x, int32_t y, int32_t width, int32_t height, gaddr<Window> parent, int32_t id, uint32_t flags);
uint32_t scroll_bar_create_vertical(ScrollBar self, int32_t x, int32_t y, int32_t height, gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_horizontal(ScrollBar self, int32_t x, int32_t y, int32_t width, gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_child_vertical(ScrollBar self, int32_t x, int32_t y, int32_t height, gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_child_horizontal(ScrollBar self, int32_t x, int32_t y, int32_t width, gaddr<Window> parent, int32_t id);

} // namespace civ3::ui

