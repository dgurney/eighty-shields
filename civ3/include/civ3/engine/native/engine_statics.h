#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t sprite_temporary_initialize(rc::Cpu& c);
Surface sprite_temporary_construct(rc::Cpu& c);
uint32_t sprite_temporary_register(rc::Cpu& c);
void sprite_temporary_destroy(rc::Cpu& c);
void unread_dword_initialize(rc::Cpu& c);
gaddr<const uint32_t> screen_pixel_format(rc::Cpu& c);
uint32_t screen_depth(rc::Cpu& c);
void direct_draw_shutdown(rc::Cpu& c);
void direct_draw_release_clipper(rc::Cpu& c);
uint32_t file_window_title_load(rc::Cpu& c);
void file_window_title_free(rc::Cpu& c);
uint32_t language_set(rc::Cpu& c, uint32_t language);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::sprite_temporary_initialize, sprite_temporary_initialize);
CIV3_NATIVE(cdecl, civ3::engine::sprite_temporary_construct, sprite_temporary_construct);
CIV3_NATIVE(cdecl, civ3::engine::sprite_temporary_register, sprite_temporary_register);
CIV3_NATIVE(cdecl, civ3::engine::sprite_temporary_destroy, sprite_temporary_destroy);
CIV3_NATIVE(cdecl, civ3::engine::unread_dword_initialize, unread_dword_initialize);
CIV3_NATIVE(cdecl, civ3::engine::screen_pixel_format, screen_pixel_format);
CIV3_NATIVE(cdecl, civ3::engine::screen_depth, screen_depth);
CIV3_NATIVE(cdecl, civ3::engine::direct_draw_shutdown, direct_draw_shutdown);
CIV3_NATIVE(cdecl, civ3::engine::direct_draw_release_clipper, direct_draw_release_clipper);
CIV3_NATIVE(cdecl, civ3::engine::file_window_title_load, file_window_title_load);
CIV3_NATIVE(cdecl, civ3::engine::file_window_title_free, file_window_title_free);
CIV3_NATIVE(cdecl, civ3::engine::language_set, language_set);
