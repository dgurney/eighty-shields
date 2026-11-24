#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t window_key_up(rc::Cpu& c, civ3::Window window, uint32_t character);
uint32_t window_raw_key_down(rc::Cpu& c, civ3::Window window, uint32_t key);

uint32_t window_key_down(rc::Cpu& c, civ3::Window window, uint32_t character, uint32_t key);
uint32_t window_left_double_click(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_double_click(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_up(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_down(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_left_released(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_up(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_down(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
uint32_t window_right_released(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_key_up, window_key_up);
CIV3_NATIVE(thiscall, civ3::engine::window_raw_key_down, window_raw_key_down);
CIV3_NATIVE(thiscall, civ3::engine::window_key_down, window_key_down);
CIV3_NATIVE(thiscall, civ3::engine::window_left_double_click, window_left_double_click);
CIV3_NATIVE(thiscall, civ3::engine::window_right_double_click, window_right_double_click);
CIV3_NATIVE(thiscall, civ3::engine::window_left_up, window_left_up);
CIV3_NATIVE(thiscall, civ3::engine::window_left_down, window_left_down);
CIV3_NATIVE(thiscall, civ3::engine::window_left_released, window_left_released);
CIV3_NATIVE(thiscall, civ3::engine::window_right_up, window_right_up);
CIV3_NATIVE(thiscall, civ3::engine::window_right_down, window_right_down);
CIV3_NATIVE(thiscall, civ3::engine::window_right_released, window_right_released);
