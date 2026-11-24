#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t key_sequence_differs(rc::Cpu& c, gaddr<const char> text, int32_t n);
void window_character(rc::Cpu& c, civ3::Window window, uint8_t ch);
uint32_t engine_input_target(rc::Cpu& c);

uint32_t window_route_key(rc::Cpu& c, civ3::Window window, uint32_t key, uint32_t down);
void window_route_move(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_left_down(rc::Cpu& c, civ3::Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_left_up(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_right_down(rc::Cpu& c, civ3::Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_right_up(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::key_sequence_differs, key_sequence_differs);
CIV3_NATIVE(thiscall, civ3::engine::window_character, window_character);
CIV3_NATIVE(cdecl, civ3::engine::engine_input_target, engine_input_target);
CIV3_NATIVE(thiscall, civ3::engine::window_route_key, window_route_key);
CIV3_NATIVE(thiscall, civ3::engine::window_route_move, window_route_move);
CIV3_NATIVE(thiscall, civ3::engine::window_route_left_down, window_route_left_down);
CIV3_NATIVE(thiscall, civ3::engine::window_route_left_up, window_route_left_up);
CIV3_NATIVE(thiscall, civ3::engine::window_route_right_down, window_route_right_down);
CIV3_NATIVE(thiscall, civ3::engine::window_route_right_up, window_route_right_up);
