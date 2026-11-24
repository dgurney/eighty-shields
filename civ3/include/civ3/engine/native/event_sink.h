#pragma once

#include "civ3/engine/timer.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t engine_sink_paint(rc::Cpu& c, WindowEventSink sink, civ3::UiRect rect);
uint32_t engine_sink_key(rc::Cpu& c, WindowEventSink sink, uint32_t key, uint32_t down);
uint32_t engine_sink_timer(rc::Cpu& c, WindowEventSink sink, civ3::EngineTimer timer);
void engine_sink_network(rc::Cpu& c, WindowEventSink sink);

uint32_t window_drag(rc::Cpu& c, civ3::Window window, int32_t x, int32_t y);
uint32_t engine_sink_hit_test(rc::Cpu& c, WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_wheel(rc::Cpu& c, WindowEventSink sink, int32_t delta, int32_t x, int32_t y);
uint32_t engine_sink_mouse_move(rc::Cpu& c, WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_left_down(rc::Cpu& c, WindowEventSink sink, uint32_t twice, int32_t x, int32_t y);
uint32_t engine_sink_left_up(rc::Cpu& c, WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_right_down(rc::Cpu& c, WindowEventSink sink, uint32_t twice, int32_t x, int32_t y);
uint32_t engine_sink_right_up(rc::Cpu& c, WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_size(rc::Cpu& c, WindowEventSink sink, int32_t width, int32_t height);
uint32_t engine_sink_char(rc::Cpu& c, WindowEventSink sink, uint32_t character);
uint32_t engine_sink_activate(rc::Cpu& c, WindowEventSink sink, uint32_t active, uint32_t minimized);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::engine_sink_paint, engine_sink_paint);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_key, engine_sink_key);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_timer, engine_sink_timer);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_network, engine_sink_network);
CIV3_NATIVE(thiscall, civ3::engine::window_drag, window_drag);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_hit_test, engine_sink_hit_test);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_wheel, engine_sink_wheel);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_mouse_move, engine_sink_mouse_move);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_left_down, engine_sink_left_down);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_left_up, engine_sink_left_up);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_right_down, engine_sink_right_down);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_right_up, engine_sink_right_up);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_size, engine_sink_size);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_char, engine_sink_char);
CIV3_NATIVE(thiscall, civ3::engine::engine_sink_activate, engine_sink_activate);
