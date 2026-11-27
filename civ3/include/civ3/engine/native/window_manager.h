#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

CIV3_GLOBAL(window_drawing_count, window_drawing_count, uint32_t);
CIV3_GLOBAL(window_drawing_order, window_drawing_order, gaddr<Window>[0x800 / sizeof(uint32_t)]);

void window_register(civ3::Window window);
void window_register_root(const Window window);
void window_unregister_root(const Window window);
void window_raise_root(const Window window);
void windows_append_drawing_order(civ3::Window window);
void windows_update();

void windows_refresh_clips();
void window_update_clip(civ3::Window window, civ3::UiRect enclosing);
uint32_t window_move(civ3::Window window, uint32_t x, uint32_t y);
void window_center(civ3::Window window);

} // namespace civ3::engine

