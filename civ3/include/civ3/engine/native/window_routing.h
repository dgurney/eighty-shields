#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t key_sequence_differs(gaddr<const char> text, int32_t n);
void window_character(civ3::Window window, uint8_t ch);
Window engine_input_target();

uint32_t window_route_key(civ3::Window window, uint32_t key, uint32_t down);
void window_route_move(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_left_down(civ3::Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_left_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_right_down(civ3::Window window, uint32_t twice, uint32_t x, uint32_t y, uint32_t alternate);
void window_route_right_up(civ3::Window window, uint32_t x, uint32_t y, uint32_t alternate);

} // namespace civ3::engine

