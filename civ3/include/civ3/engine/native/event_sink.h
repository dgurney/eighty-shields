#pragma once

#include "civ3/engine/timer.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t engine_sink_paint(WindowEventSink sink, civ3::UiRect rect);
uint32_t engine_sink_key(WindowEventSink sink, uint32_t key, uint32_t down);
Word engine_sink_timer(WindowEventSink sink, civ3::EngineTimer timer);
void engine_sink_network(WindowEventSink sink);

uint32_t window_drag(civ3::Window window, int32_t x, int32_t y);
uint32_t engine_sink_hit_test(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_wheel(WindowEventSink sink, int32_t delta, int32_t x, int32_t y);
uint32_t engine_sink_mouse_move(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_left_down(WindowEventSink sink, uint32_t twice, int32_t x, int32_t y);
uint32_t engine_sink_left_up(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_right_down(WindowEventSink sink, uint32_t twice, int32_t x, int32_t y);
uint32_t engine_sink_right_up(WindowEventSink sink, int32_t x, int32_t y);
uint32_t engine_sink_size(WindowEventSink sink, int32_t width, int32_t height);
uint32_t engine_sink_char(WindowEventSink sink, uint32_t character);
uint32_t engine_sink_activate(WindowEventSink sink, uint32_t active, uint32_t minimized);

} // namespace civ3::engine

