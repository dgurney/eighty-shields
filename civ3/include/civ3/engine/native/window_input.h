#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t window_key_up(civ3::Window window, uint32_t character);
uint32_t window_raw_key_down(civ3::Window window, uint32_t key);

uint32_t window_key_down(civ3::Window window, uint32_t character, uint32_t key);
uint32_t window_left_double_click(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_double_click(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_down(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_released(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_down(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_released(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);

} // namespace civ3::engine

