#pragma once

#include "civ3/guest/native.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"

namespace civ3 {
struct Sprite;
}

namespace civ3::engine {

uint32_t engine_start(gaddr<const char> path, gaddr<const char> title, uint32_t flags, uint32_t resource);
uint32_t engine_shutdown();
uint32_t engine_cursor_metrics();
void engine_cursor_sprite_release();
Sprite engine_cursor_sprite_construct();
void engine_cursor_sprite_destroy();
uint32_t engine_cursor_sprite_at_exit();
uint32_t engine_cursor_sprite_init();

} // namespace civ3::engine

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

namespace civ3::engine {

uint32_t feedback_initialize(uint32_t instance, uint32_t window);
void feedback_shutdown();
uint32_t feedback_on();
uint32_t feedback_play(gaddr<const char> name);
uint32_t feedback_stop(gaddr<const char> name);

} // namespace civ3::engine

namespace civ3::engine {

uint32_t engine_release_jgl();
WindowGraphics engine_load_jgl(gaddr<const char> path);
uint32_t engine_ui_shutdown();

// The current root for engine input (window_show, 0x00607260).
CIV3_GLOBAL(input_root, engine_input_root, gaddr<Window>);
uint32_t engine_ui_init();
void window_show(civ3::Window window);

} // namespace civ3::engine
