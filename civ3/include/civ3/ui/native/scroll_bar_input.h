#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::ui {

civ3::ScrollBar scroll_bar_construct(rc::Cpu& c, civ3::ScrollBar self);
uint32_t scroll_bar_reset(rc::Cpu& c, civ3::ScrollBar self);
uint32_t scroll_bar_thumb_rect(rc::Cpu& c, civ3::ScrollBar self, civ3::UiRect rect);
void scroll_bar_release(rc::Cpu& c, civ3::ScrollBar self, uint32_t unused_arg_0, uint32_t unused_arg_1);
void scroll_bar_drop(rc::Cpu& c, civ3::ScrollBar self, uint32_t unused_arg_0, uint32_t unused_arg_1);

void scroll_bar_destruct(rc::Cpu& c, ScrollBar self);
void scroll_bar_draw(rc::Cpu& c, ScrollBar self);
uint32_t scroll_bar_resize(rc::Cpu& c, ScrollBar self, int32_t width, int32_t height);
void scroll_bar_mouse_move(rc::Cpu& c, ScrollBar self, int32_t x, int32_t y);
void scroll_bar_press(rc::Cpu& c, ScrollBar self, int32_t x, int32_t y);
uint32_t scroll_bar_key(rc::Cpu& c, ScrollBar self, uint32_t character, uint32_t key);
uint32_t scroll_bar_arrow_repeat(rc::Cpu& c, ScrollBar self, uint32_t arrow);
void scroll_bar_arrow_click(rc::Cpu& c, ScrollBar self, uint32_t arrow);

uint32_t scroll_bar_create(rc::Cpu& c, ScrollBar self, int32_t x, int32_t y, int32_t width, int32_t height,
                                     gaddr<Window> parent, int32_t id, uint32_t flags);
uint32_t scroll_bar_create_vertical(rc::Cpu& c, ScrollBar self, int32_t x, int32_t y, int32_t height,
                                              gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_horizontal(rc::Cpu& c, ScrollBar self, int32_t x, int32_t y, int32_t width,
                                                gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_child_vertical(rc::Cpu& c, ScrollBar self, int32_t x, int32_t y, int32_t height,
                                                    gaddr<Window> parent, int32_t id);
uint32_t scroll_bar_create_child_horizontal(rc::Cpu& c, ScrollBar self, int32_t x, int32_t y, int32_t width,
                                                      gaddr<Window> parent, int32_t id);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_construct, scroll_bar_construct);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_reset, scroll_bar_reset);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_thumb_rect, scroll_bar_thumb_rect);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_release, scroll_bar_release);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_drop, scroll_bar_drop);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_destruct, scroll_bar_destruct);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_draw, scroll_bar_draw);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_resize, scroll_bar_resize);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_mouse_move, scroll_bar_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_press, scroll_bar_press);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_key, scroll_bar_key);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_arrow_repeat, scroll_bar_arrow_repeat);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_arrow_click, scroll_bar_arrow_click);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_create, scroll_bar_create);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_create_vertical, scroll_bar_create_vertical);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_create_horizontal, scroll_bar_create_horizontal);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_create_child_vertical, scroll_bar_create_child_vertical);
CIV3_NATIVE(thiscall, civ3::ui::scroll_bar_create_child_horizontal, scroll_bar_create_child_horizontal);
