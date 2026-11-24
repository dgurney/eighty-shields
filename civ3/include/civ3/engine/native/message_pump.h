#pragma once

#include "civ3/guest/override.h"

namespace civ3::engine {

CIV3_GLOBAL(engine_pump_mask, engine_pump_mask, uint32_t);
uint32_t engine_poll_movies(rc::Cpu& c);

uint32_t pump_frame(rc::Cpu& c);
uint32_t pump_messages_step(rc::Cpu& c);
uint32_t pump_messages_idle(rc::Cpu& c);
uint32_t cursor_update(rc::Cpu& c);
uint32_t pump_messages(rc::Cpu& c);
uint32_t pump_paint_step(rc::Cpu& c);
uint32_t flush_paint_messages(rc::Cpu& c);
uint32_t pump_keyboard_step(rc::Cpu& c);
uint32_t pump_keyboard(rc::Cpu& c);
uint32_t pump_mouse_step(rc::Cpu& c);
uint32_t pump_mouse(rc::Cpu& c);
uint32_t game_prepare_screens(rc::Cpu& c);
uint32_t pump_discard_keys(rc::Cpu& c);
uint32_t pump_discard_mouse(rc::Cpu& c);
uint32_t timer_flush_messages(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::pump_frame, pump_frame);
CIV3_NATIVE(cdecl, civ3::engine::pump_messages_step, pump_messages_step);
CIV3_NATIVE(cdecl, civ3::engine::pump_messages_idle, pump_messages_idle);
CIV3_NATIVE(cdecl, civ3::engine::cursor_update, cursor_update);
CIV3_NATIVE(cdecl, civ3::engine::pump_messages, pump_messages);
CIV3_NATIVE(cdecl, civ3::engine::pump_paint_step, pump_paint_step);
CIV3_NATIVE(cdecl, civ3::engine::flush_paint_messages, flush_paint_messages);
CIV3_NATIVE(cdecl, civ3::engine::pump_keyboard_step, pump_keyboard_step);
CIV3_NATIVE(cdecl, civ3::engine::pump_keyboard, pump_keyboard);
CIV3_NATIVE(cdecl, civ3::engine::pump_mouse_step, pump_mouse_step);
CIV3_NATIVE(cdecl, civ3::engine::pump_mouse, pump_mouse);
CIV3_NATIVE(cdecl, civ3::engine::game_prepare_screens, game_prepare_screens);
CIV3_NATIVE(cdecl, civ3::engine::pump_discard_keys, pump_discard_keys);
CIV3_NATIVE(cdecl, civ3::engine::pump_discard_mouse, pump_discard_mouse);
CIV3_NATIVE(cdecl, civ3::engine::timer_flush_messages, timer_flush_messages);
CIV3_NATIVE(cdecl, civ3::engine::engine_poll_movies, engine_poll_movies);
