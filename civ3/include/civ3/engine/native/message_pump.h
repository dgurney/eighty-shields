#pragma once

#include "civ3/guest/override.h"

namespace civ3::engine {

CIV3_GLOBAL(engine_pump_mask, engine_pump_mask, uint32_t);
uint32_t engine_poll_movies();

uint32_t pump_frame();
uint32_t pump_messages_step();
uint32_t pump_messages_idle();
uint32_t cursor_update();
uint32_t pump_messages();
uint32_t pump_paint_step();
uint32_t flush_paint_messages();
uint32_t pump_keyboard_step();
uint32_t pump_keyboard();
uint32_t pump_mouse_step();
uint32_t pump_mouse();
uint32_t game_prepare_screens();
uint32_t pump_discard_keys();
uint32_t pump_discard_mouse();
uint32_t timer_flush_messages();

} // namespace civ3::engine

