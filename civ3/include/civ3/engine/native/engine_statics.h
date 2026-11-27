#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t sprite_temporary_initialize();
Surface sprite_temporary_construct();
uint32_t sprite_temporary_register();
void sprite_temporary_destroy();
void unread_dword_initialize();
gaddr<const uint32_t> screen_pixel_format();
uint32_t screen_depth();
void direct_draw_shutdown();
void direct_draw_release_clipper();
uint32_t file_window_title_load();
void file_window_title_free();
uint32_t language_set(uint32_t language);

} // namespace civ3::engine

