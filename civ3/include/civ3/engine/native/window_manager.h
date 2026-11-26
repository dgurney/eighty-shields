#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

CIV3_GLOBAL(window_drawing_count, window_drawing_count, uint32_t);
CIV3_GLOBAL(window_drawing_order, window_drawing_order, gaddr<Window>[0x800 / sizeof(uint32_t)]);

void window_register(rc::Cpu& c, civ3::Window window);
void window_register_root(rc::Cpu& c, const Window window);
void window_unregister_root(rc::Cpu& c, const Window window);
void window_raise_root(rc::Cpu& c, const Window window);
void windows_append_drawing_order(rc::Cpu& c, civ3::Window window);
void windows_update(rc::Cpu& c);

void windows_refresh_clips(rc::Cpu& c);
void window_update_clip(rc::Cpu& c, civ3::Window window, civ3::UiRect enclosing);
uint32_t window_move(rc::Cpu& c, civ3::Window window, uint32_t x, uint32_t y);
void window_center(rc::Cpu& c, civ3::Window window);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_register, window_register);
CIV3_NATIVE(cdecl, civ3::engine::window_register_root, window_register_root);
CIV3_NATIVE(cdecl, civ3::engine::window_unregister_root, window_unregister_root);
CIV3_NATIVE(cdecl, civ3::engine::window_raise_root, window_raise_root);
CIV3_NATIVE(cdecl, civ3::engine::windows_append_drawing_order, windows_append_drawing_order);
CIV3_NATIVE(cdecl, civ3::engine::windows_update, windows_update);
CIV3_NATIVE(cdecl, civ3::engine::windows_refresh_clips, windows_refresh_clips);
CIV3_NATIVE(cdecl, civ3::engine::window_update_clip, window_update_clip);
CIV3_NATIVE(thiscall, civ3::engine::window_move, window_move);
CIV3_NATIVE(thiscall, civ3::engine::window_center, window_center);
