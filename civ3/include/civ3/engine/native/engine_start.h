#pragma once

#include "civ3/guest/native.h"

namespace civ3 {
struct Sprite;
}

namespace civ3::engine {

uint32_t engine_start(rc::Cpu& c, gaddr<const char> path, gaddr<const char> title, uint32_t flags, uint32_t resource);
uint32_t engine_shutdown(rc::Cpu& c);
uint32_t engine_cursor_metrics(rc::Cpu& c);
void engine_cursor_sprite_release(rc::Cpu& c);
Sprite engine_cursor_sprite_construct(rc::Cpu& c);
void engine_cursor_sprite_destroy(rc::Cpu& c);
uint32_t engine_cursor_sprite_at_exit(rc::Cpu& c);
uint32_t engine_cursor_sprite_init(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::engine_shutdown, engine_shutdown);
CIV3_NATIVE(cdecl, civ3::engine::engine_cursor_metrics, engine_cursor_metrics);
CIV3_NATIVE(cdecl, civ3::engine::engine_cursor_sprite_release, engine_cursor_sprite_release);
CIV3_NATIVE(cdecl, civ3::engine::engine_cursor_sprite_construct, engine_cursor_sprite_construct);
CIV3_NATIVE(cdecl, civ3::engine::engine_cursor_sprite_destroy, engine_cursor_sprite_destroy);
CIV3_NATIVE(cdecl, civ3::engine::engine_cursor_sprite_at_exit, engine_cursor_sprite_at_exit);
CIV3_NATIVE(cdecl, civ3::engine::engine_cursor_sprite_init, engine_cursor_sprite_init);
CIV3_NATIVE(cdecl, civ3::engine::engine_start, engine_start);
