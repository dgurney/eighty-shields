#pragma once

#include "civ3/guest/native.h"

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

